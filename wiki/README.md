# The wiki

The [GitHub wiki](https://github.com/yoirchalks/sugya/wiki) is built from this
repository. When documentation changes on `main`, `.github/workflows/wiki.yml` builds
it again and replaces every page, so do not edit the wiki on GitHub.

- Most pages are sections of `README.md`, `DEVELOPMENT.md`, `tutorials/README.md` and
  `vscode-sugya/README.md`. Edit those files.
- `pages/` holds the pages that exist only in the wiki, such as the vocabulary.
- `build.py` lists which sections make up each page. A section that is not listed
  is added to the page of the section before it.

Build it locally into a folder of your choice:

```sh
python3 wiki/build.py /tmp/sugya-wiki
```
