"""Build the GitHub wiki from the documentation: python3 wiki/build.py OUTPUT"""
import pathlib
import posixpath
import re
import shutil
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
BLOB = 'https://github.com/yoirchalks/sugya/blob/main/'
README, GUIDE = 'README.md', 'DEVELOPMENT.md'
TUTORIALS, EXTENSION = 'tutorials/README.md', 'vscode-sugya/README.md'

# The sections of each page. A section brings along its subsections, except those
# that are listed themselves.
PAGES = {
    'Getting-Started': [(README, [
        'Requirements', 'Set up the project', 'Run a Sugya program', 'Create your first program'])],
    'Language-Basics': [(README, [
        'Understand the basic language', 'Variables', 'Constants', 'Integers', 'Types of numbers', 'Text', 'Printing', 'Comments'])],
    'Input-and-Files': [(README, ['Input', 'Files'])],
    'Mathematics': [(README, ['Mathematics', 'Complex numbers', 'Waves in a signal'])],
    'Windows-and-Graphics': [(README, ['Windows and components', 'Shapes', 'Events'])],
    'Conditions-and-Loops': [(README, ['Conditions and loops'])],
    'Functions': [(README, ['Functions'])],
    'Classes-and-Objects': [(README, [
        'Classes and objects', 'Inheritance', 'Private members', 'Interfaces',
        'Empty references and circles', 'Current object limitations'])],
    'Arrays-and-Maps': [(README, ['Arrays', 'Maps'])],
    'Programs-of-Several-Files': [(README, ['Programs of several files'])],
    'Packages': [(README, ['Packages'])],
    'Command-Line': [(README, ['Use the launcher'])],
    'VS-Code-Extension': [(EXTENSION, ['Sugya VS Code Extension'])],
    'Debugging': [(README, ['Debug a program']), (GUIDE, ['Trace mode'])],
    'Tutorials': [(TUTORIALS, ['Learn Sugya'])],
    'Contributing': [
        (GUIDE, ['Development goals', 'Build and test workflow']), (README, ['Run the tests']),
        (GUIDE, ['Review checklist', 'Safe refactoring principles'])],
    'Compiler-Architecture': [
        (README, ['Project files']),
        (GUIDE, ['Repository map', 'Compiler architecture', 'Type and declaration rules',
                 'Suggested future architecture'])],
    'Memory-and-Calling-Conventions': [(GUIDE, ['Memory and ownership rules', 'Calling convention'])],
    'Extending-Sugya': [(GUIDE, [
        'Adding a language feature', 'Adding a runtime operation', 'Adding a class or object feature'])],
    'Status-and-Limitations': [(GUIDE, ['Feature status', 'Known limitations'])],
}
# Covered by pages/Home.md and the extension's own page.
SKIPPED = {README: ['Sugya', 'Use the VS Code extension', 'Next steps'],
           GUIDE: ['Sugya Development Guide']}


def warn(message):
    print('::warning::' + message)


def sections(file):
    """The headings of a file, as [level, title, lines]. Code blocks have none."""
    found, code = [], False
    for line in (ROOT / file).read_text(encoding='utf-8').splitlines():
        if line.startswith('```'):
            code = not code
        heading = None if code else re.match(r'(#+) (?:\d+\. )?(.*)', line)
        if heading:
            found.append([len(heading[1]), heading[2], []])
        elif found:
            found[-1][2].append(line)
    return found


def assign():
    """Which section goes to which page: {(file, title): [(level, title, text)]}."""
    listed = {(file, title) for parts in PAGES.values() for file, titles in parts for title in titles}
    result = {}
    for file in (README, GUIDE, TUTORIALS, EXTENSION):
        skipped = SKIPPED.get(file, [])
        level, owner = 0, None
        for depth, title, lines in sections(file):
            if (file, title) in listed:
                if (file, title) in result:
                    sys.exit(f'{file}: the section "{title}" appears twice')
                level, owner = depth, (file, title)
                result[owner] = []
            elif title in skipped:
                owner = None
                continue
            elif owner is None:
                warn(f'{file}: "{title}" is on no page of the wiki')
                continue
            elif depth <= level:
                warn(f'{file}: "{title}" is not in wiki/build.py, so it follows "{owner[1]}"')
            result[owner].append((depth, title, absolute('\n'.join(lines).strip(), file)))
    for file, title in sorted(listed - result.keys()):
        warn(f'{file}: there is no section "{title}", which wiki/build.py lists')
    return result


def absolute(text, file):
    """Relative links lead to the repository. Those within a page stay."""
    def replace(link):
        if re.match(r'\w+:|#', link[1]):
            return link[0]
        return '](' + BLOB + posixpath.normpath(posixpath.join(posixpath.dirname(file), link[1])) + ')'
    return re.sub(r'\]\(([^)\s]+)\)', replace, text)


def page(parts, assigned):
    chunks = [chunk for file, titles in parts for title in titles for chunk in assigned.get((file, title), [])]
    if not chunks:
        return ''
    # GitHub shows the name of the page as its title, so headings begin at level 2.
    top = min(depth for depth, _, _ in chunks[1:] or chunks)
    # A first section that introduces the others needs no heading of its own.
    intro = len(chunks) == 1 or chunks[0][0] < top
    text = []
    for number, (depth, title, body) in enumerate(chunks):
        if number or not intro:
            text.append('#' * (depth - top + 2) + ' ' + title)
        if body:
            text.append(body)
    return '\n\n'.join(text) + '\n'


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    output = pathlib.Path(sys.argv[1])
    output.mkdir(parents=True, exist_ok=True)
    assigned = assign()
    built = {name: page(parts, assigned) for name, parts in PAGES.items()}
    empty = [name for name, text in built.items() if not text]
    if empty:
        sys.exit('No content for: ' + ', '.join(empty))
    for name, text in built.items():
        (output / f'{name}.md').write_text(text, encoding='utf-8')
    for file in (ROOT / 'wiki/pages').glob('*.md'):
        shutil.copy(file, output)


main()
