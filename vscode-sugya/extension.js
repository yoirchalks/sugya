const vscode = require("vscode");
const os = require("os");
const path = require("path");
const fs = require("fs");
const { execFile } = require("child_process");

const DIAGNOSTIC_SOURCE = "Sugya";

const WINDOWS = process.platform === "win32";

function shellQuote(value) {
  if (WINDOWS) {
    return `"${value}"`;
  }
  return `'${String(value).replace(/'/g, `'\"'\"'`)}'`;
}

function workspaceRoot(document) {
  const folder = vscode.workspace.getWorkspaceFolder(document.uri);
  return folder ? folder.uri.fsPath : path.dirname(document.uri.fsPath);
}

function configuration(document) {
  return vscode.workspace.getConfiguration("sugya", document?.uri);
}

async function isFile(file) {
  try {
    return (await fs.promises.stat(file)).isFile();
  } catch (_) {
    return false;
  }
}

// The Windows launcher sits beside the shell launcher.
function launcherName(name) {
  return WINDOWS && !path.extname(name) ? `${name}.cmd` : name;
}

function pathCandidates(name) {
  return (process.env.PATH || "")
    .split(path.delimiter)
    .filter((directory) => path.isAbsolute(directory))
    .map((directory) => path.join(directory, name));
}

function localCandidates(document, extensionPath, name) {
  const candidates = [];
  const folder = document && vscode.workspace.getWorkspaceFolder(document.uri);
  const folders = folder ? [folder] : vscode.workspace.workspaceFolders || [];
  for (const { uri } of folders) {
    candidates.push(path.resolve(uri.fsPath, name));
  }
  if (document && !document.isUntitled) {
    candidates.push(path.resolve(path.dirname(document.uri.fsPath), name));
  }
  candidates.push(path.resolve(extensionPath, name));
  // The repository keeps the extension in a directory beside the launcher.
  candidates.push(path.resolve(extensionPath, "..", name));
  return candidates;
}

// Returns the existing launchers, without duplicates, in order of preference.
async function existingLaunchers(candidates) {
  const found = [];
  for (const candidate of candidates) {
    if (await isFile(candidate)) {
      // The launcher finds sugya.cpp beside itself, so follow symbolic links.
      const real = await fs.promises.realpath(candidate);
      if (!found.includes(real)) {
        found.push(real);
      }
    }
  }
  return found;
}

function detectCompilers(document, extensionPath) {
  const name = launcherName("sugya");
  return existingLaunchers([
    ...localCandidates(document, extensionPath, name),
    ...pathCandidates(name)
  ]);
}

class CompilerNotFound extends Error {}

async function resolveCompiler(document, extensionPath) {
  const setting = configuration(document).get("compilerPath", "").trim();
  if (!setting) {
    const [detected] = await detectCompilers(document, extensionPath);
    if (detected) {
      return detected;
    }
    throw new CompilerNotFound("No Sugya compiler was found.");
  }

  const configured = launcherName(setting.replace(/^~(?=[\\/])/, os.homedir()));
  let candidates;
  if (path.isAbsolute(configured)) {
    candidates = [configured];
  } else {
    candidates = localCandidates(document, extensionPath, configured);
    if (!/[\\/]/.test(configured)) {
      candidates.push(...pathCandidates(configured));
    }
  }
  const [compiler] = await existingLaunchers(candidates);
  if (compiler) {
    return compiler;
  }
  throw new CompilerNotFound(`Cannot find the Sugya compiler "${setting}".`);
}

function compilerArguments(mode, document, optimized) {
  const args = [mode, document.uri.fsPath];
  if (optimized) {
    args.push("-O");
  }
  return args;
}

function execLauncher(compilerPath, args, cwd) {
  // cmd /s strips the outer quotes and keeps the ones around each argument.
  const [program, programArgs] = WINDOWS
    ? ["cmd.exe", ["/d", "/s", "/c", `"${[compilerPath, ...args].map(shellQuote).join(" ")}"`]]
    : ["bash", [compilerPath, ...args]];
  return new Promise((resolve) => {
    execFile(
      program,
      programArgs,
      {
        cwd,
        windowsVerbatimArguments: WINDOWS,
        maxBuffer: 5 * 1024 * 1024
      },
      (error, stdout, stderr) => {
        resolve({
          error,
          stdout: String(stdout || ""),
          stderr: String(stderr || "")
        });
      }
    );
  });
}

function runCompiler(compilerPath, mode, document, optimized) {
  return execLauncher(
    compilerPath,
    compilerArguments(mode, document, optimized),
    workspaceRoot(document)
  );
}

// Without arguments the launcher only prints its usage.
async function isLauncher(file) {
  const { stderr } = await execLauncher(file, [], path.dirname(file));
  return /Usage: .*build\|run\|asm/.test(stderr);
}

async function currentSugyaDocument() {
  const editor = vscode.window.activeTextEditor;
  if (!editor || editor.document.languageId !== "sugya") {
    throw new Error("Open a Sugya file first.");
  }
  await editor.document.save();
  return editor.document;
}

function compilerError(result) {
  const text = result.stderr.trim() || result.error?.message || "Compiler failed.";
  const match = text.match(/קשיא בשורה (\d+) — ([^\r\n]+)/);
  if (match) {
    return `Line ${match[1]}: ${match[2]}`;
  }
  return text;
}

function parseDiagnostic(document, stderr) {
  // An error in an imported file is shown on the first line of this one.
  const imported = stderr.match(/קשיא (בקובץ .+ בשורה \d+ — [^\r\n]+)/);
  const match = imported
    ? [null, "1", imported[1]]
    : stderr.match(/קשיא בשורה (\d+) — ([^\r\n]+)/);
  if (!match) {
    return null;
  }

  const line = Math.max(0, Number(match[1]) - 1);
  const lineLength = line < document.lineCount
    ? document.lineAt(line).text.length
    : 0;
  const range = new vscode.Range(line, 0, line, lineLength);
  return new vscode.Diagnostic(
    range,
    match[2],
    vscode.DiagnosticSeverity.Error
  );
}

async function checkDocument(document, compilerPath, diagnostics) {
  const config = configuration(document);
  const optimized = config.get("optimized", false);
  const result = await runCompiler(
    compilerPath,
    "asm",
    document,
    optimized
  );

  diagnostics.delete(document.uri);
  if (result.error) {
    const diagnostic = parseDiagnostic(document, result.stderr);
    if (diagnostic) {
      diagnostic.source = DIAGNOSTIC_SOURCE;
      diagnostics.set(document.uri, [diagnostic]);
      return [diagnostic];
    }
    throw new Error(compilerError(result));
  }
  return [];
}

function terminalCommand(compilerPath, mode, document, optimized) {
  const args = compilerArguments(mode, document, optimized);
  const command = [compilerPath, ...args].map(shellQuote).join(" ");
  return WINDOWS ? command : `bash ${command}`;
}

async function getCompilerAndDocument(context) {
  const document = await currentSugyaDocument();
  const compilerPath = await resolveCompiler(document, context.extensionPath);
  return { document, compilerPath };
}

function activate(context) {
  const diagnostics =
    vscode.languages.createDiagnosticCollection(DIAGNOSTIC_SOURCE);
  context.subscriptions.push(diagnostics);

  const status = vscode.window.createStatusBarItem(
    "sugya.compiler",
    vscode.StatusBarAlignment.Right,
    100
  );
  status.name = "Sugya Compiler";
  status.command = "sugya.selectCompiler";
  context.subscriptions.push(status);

  function activeSugyaDocument() {
    const document = vscode.window.activeTextEditor?.document;
    return document?.languageId === "sugya" ? document : undefined;
  }

  async function updateStatus() {
    const document = activeSugyaDocument();
    if (!document) {
      status.hide();
      return;
    }
    let compiler;
    let problem;
    try {
      compiler = await resolveCompiler(document, context.extensionPath);
    } catch (error) {
      problem = error.message;
    }
    // The active editor may have changed while the files were checked.
    if (activeSugyaDocument() !== document) {
      return;
    }
    status.text = compiler ? "Sugya" : "$(warning) Select Sugya Compiler";
    status.tooltip = compiler
      ? `Sugya compiler: ${compiler}\nClick to change it.`
      : problem;
    status.backgroundColor = compiler
      ? undefined
      : new vscode.ThemeColor("statusBarItem.warningBackground");
    status.show();
  }

  async function saveCompilerPath(document, value) {
    const config = configuration(document);
    const current = config.inspect("compilerPath");
    // Write where the setting already is, or the old value would still win.
    let target = vscode.ConfigurationTarget.Global;
    if (current?.workspaceFolderValue !== undefined) {
      target = vscode.ConfigurationTarget.WorkspaceFolder;
    } else if (current?.workspaceValue !== undefined) {
      target = vscode.ConfigurationTarget.Workspace;
    }
    await config.update("compilerPath", value, target);
  }

  async function selectCompiler() {
    const document = activeSugyaDocument();
    const detected = await detectCompilers(document, context.extensionPath);
    const choice = await vscode.window.showQuickPick(
      [
        {
          label: "$(folder-opened) Browse...",
          description: `Choose the ${launcherName("sugya")} file`,
          action: "browse"
        },
        {
          label: "$(search) Detect automatically",
          description: detected[0] || "Nothing found yet",
          action: "detect"
        },
        ...detected.map((file) => ({
          label: path.basename(file),
          description: file,
          file
        }))
      ],
      { title: "Select Sugya Compiler", matchOnDescription: true }
    );
    if (!choice) {
      return;
    }
    if (choice.action === "detect") {
      await saveCompilerPath(document, undefined);
      return;
    }

    let file = choice.file;
    if (choice.action === "browse") {
      const selected = await vscode.window.showOpenDialog({
        title: "Select Sugya Compiler",
        openLabel: "Select Compiler",
        canSelectMany: false
      });
      if (!selected) {
        return;
      }
      file = launcherName(selected[0].fsPath);
    }
    if (!(await isLauncher(file))) {
      throw new CompilerNotFound(
        `"${file}" is not the Sugya launcher. Choose the ` +
          `${launcherName("sugya")} file that sits beside sugya.cpp.`
      );
    }
    await saveCompilerPath(document, file);
  }

  async function showError(error) {
    if (!(error instanceof CompilerNotFound)) {
      vscode.window.showErrorMessage(error.message);
      return;
    }
    const select = "Select Compiler";
    if ((await vscode.window.showErrorMessage(error.message, select)) === select) {
      await vscode.commands.executeCommand("sugya.selectCompiler");
    }
  }

  async function runCommand(mode) {
    try {
      const { document, compilerPath } =
        await getCompilerAndDocument(context);
      const config = configuration(document);
      const optimized = config.get("optimized", false);
      const terminal = vscode.window.createTerminal({
        name: "Sugya",
        cwd: workspaceRoot(document),
        shellPath: WINDOWS ? "cmd.exe" : undefined
      });
      terminal.sendText(
        terminalCommand(compilerPath, mode, document, optimized)
      );
      terminal.show();
    } catch (error) {
      await showError(error);
    }
  }

  context.subscriptions.push(
    vscode.commands.registerCommand("sugya.selectCompiler", async () => {
      try {
        await selectCompiler();
      } catch (error) {
        await showError(error);
      }
    }),
    vscode.commands.registerCommand("sugya.run", () => runCommand("run")),
    vscode.commands.registerCommand("sugya.build", () => runCommand("build")),
    vscode.commands.registerCommand("sugya.asm", async () => {
      try {
        const { document, compilerPath } =
          await getCompilerAndDocument(context);
        const config = configuration(document);
        const optimized = config.get("optimized", false);
        const result = await runCompiler(
          compilerPath,
          "asm",
          document,
          optimized
        );
        if (result.error) {
          throw new Error(compilerError(result));
        }
        const assembly = await vscode.workspace.openTextDocument({
          language: "plaintext",
          content: result.stdout
        });
        await vscode.window.showTextDocument(assembly);
      } catch (error) {
        await showError(error);
      }
    }),
    vscode.commands.registerCommand("sugya.check", async () => {
      try {
        const { document, compilerPath } =
          await getCompilerAndDocument(context);
        const found = await checkDocument(
          document,
          compilerPath,
          diagnostics
        );
        if (found.length) {
          vscode.window.showErrorMessage(
            `Sugya check failed: ${found[0].message}`
          );
        } else {
          vscode.window.showInformationMessage("Sugya check passed.");
        }
      } catch (error) {
        await showError(error);
      }
    })
  );

  async function checkIfEnabled(document) {
    if (
      document.languageId !== "sugya" ||
      document.isUntitled ||
      !configuration(document).get("checkOnSave", true)
    ) {
      return;
    }
    try {
      const compilerPath = await resolveCompiler(
        document,
        context.extensionPath
      );
      await checkDocument(document, compilerPath, diagnostics);
    } catch (_) {
      diagnostics.delete(document.uri);
    }
  }

  context.subscriptions.push(
    vscode.workspace.onDidSaveTextDocument(checkIfEnabled),
    vscode.workspace.onDidOpenTextDocument(checkIfEnabled),
    vscode.window.onDidChangeActiveTextEditor(updateStatus),
    vscode.workspace.onDidChangeConfiguration((event) => {
      if (event.affectsConfiguration("sugya")) {
        updateStatus();
        vscode.workspace.textDocuments.forEach(checkIfEnabled);
      }
    }),
    vscode.workspace.onDidCloseTextDocument((document) => {
      diagnostics.delete(document.uri);
    })
  );

  updateStatus();
  // Files that were open before activation do not raise an open event.
  vscode.workspace.textDocuments.forEach(checkIfEnabled);
}

function deactivate() {}

module.exports = {
  activate,
  deactivate
};
