# Cantor Documentation Generator

Generates QtHelp files (.qhc/.qch) from upstream HTML documentation for Cantor's backends.

## Quick Start

```bash
# List available backend configs
python generate.py --list

# Generate from existing HTML docs you downloaded manually
python generate.py maxima-5.47 --html-dir /path/to/maxima-html/

# Or download and generate in one step (if source_url is configured)
python generate.py python-3.12 --download
```

## Requirements

- Python 3.9+
- `pyyaml` and `beautifulsoup4`: `pip install pyyaml beautifulsoup4`
- `qhelpgenerator` (from Qt): on most systems, install `qt6-tools` or `qttools6-dev`

## Adding a New Backend Version

1. Copy an existing config from `backends/` as a template
2. Update: `name`, `version`, `namespace`, `source_url` (if downloadable), `toc`, `keywords`
3. Run: `python generate.py your-backend-version --download` (or `--html-dir`)

## Config Structure (backends/*.yaml)

```yaml
name: Python                              # Display name
version: "3.12"                           # Version string
namespace: org.kde.python.3.12            # QtHelp namespace (must be unique)

source_url: https://...tar.bz2            # Optional: URL to download docs
extract_subdir: python-3.12-docs-html     # Subdirectory after extraction

filter_name: Python                       # QtHelp filter name
filter_attributes:                        # Filter attributes
  - Python Documentation
  - "3.12"

keywords:                                 # How to scrape keywords for search
  files:                                  # Index file(s) to parse
    - genindex-all.html
  selector: "a"                           # CSS selector for keyword links
  name_from: text                         # 'text' or 'code' (for <code> tags)

files:                                    # Glob patterns for files to include
  - "*.html"
  - "_static/*"
  - "main.css"

toc:                                      # Table of contents structure
  - title: "Python 3.12 Documentation"
    ref: "index.html"
    children:
      - title: "Tutorial"
        ref: "tutorial/index.html"
```

## Output

Generated files appear in `build/<config-name>/` (or the HTML source dir):
- `help.qhp` - QtHelp project file
- `help.qhcp` - QtHelp collection project file  
- `help.qch` - Compiled help (upload this)
- `help.qhc` - Help collection (upload this)

Upload `help.qhc` and `help.qch` with a screenshot to the [KDE Store](https://store.kde.org/browse?cat=650&ord=latest).

## Styling

The generator copies `main.css` into the docs and injects a `<link>` tag into all HTML files. Edit `main.css` to customize the unified appearance across all backends.
