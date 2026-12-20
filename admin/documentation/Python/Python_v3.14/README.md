# Python 3.14 QtHelp generator

This generator creates a QtHelp project for the Python 3.14.11 documentation.
By default it includes the Tutorial, Built-ins reference, Library reference,
and Language reference sections in one combined QtHelp file.

```bash
python qthelp_generator.py
```

The default HTML source is
`../python-3.14-docs-html`, and generated files are written to `build/`.
Use `--html-dir` or `--output-dir` to override those locations.

To generate a project containing only one section:

```bash
python qthelp_generator.py --sections tutorial --output-dir build/tutorial
```

The combined project is recommended because all four sections belong to the
same Python manual and share assets and cross-links. Separate projects are
available through `--sections` when a smaller, independently loadable help
file is needed.

The top-level QtHelp node points to the first selected section's index. With
the default selection it opens the Tutorial landing page instead of the
original Python landing page, which contains links to excluded sections.

The combined project has one merged QtHelp index. The generator reads Python's
global `genindex-all.html`, filters entries to the selected sections, and
writes all matching entries into one `<keywords>` block. A keyword appearing
in multiple sections can therefore have multiple targets. A section-only
project uses the same merged index, but contains only entries for that section.

The generator removes Sphinx's mobile header, navigation bars, sidebar, and
scripts from the copied HTML. It keeps only the previous/next links in a
minimal footer. The documentation body is kept with its original classes and
styling so it remains suitable for embedding in QtHelp.
