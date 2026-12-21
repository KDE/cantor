# NumPy 2.5 QtHelp generator

This generator creates a QtHelp project for the NumPy 2.5 documentation.
By default it combines the Getting Started, User Guide, and API Reference
sections in one QtHelp file.

```bash
python qthelp_generator.py
```

The default HTML source is
`$HOME/Downloads/numpy-2.5-html`, and generated files
are written to `build/`. Use `--html-dir` or `--output-dir` to override those
locations.

The top-level QtHelp node points to the Getting Started page. The combined
project has one merged QtHelp index. Keywords are read from NumPy's
`genindex.html` and filtered to the selected section pages.

The generator removes NumPy's Sphinx header, sidebars, footer, and scripts
from the copied HTML. It keeps only the previous/next links in a minimal
footer. The documentation body and its original styles remain intact.
