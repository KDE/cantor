# Cantor Documentation Generator

Generates QtHelp files (.qhc/.qch) from upstream HTML documentation for Cantor's backends.

## Quick Start

```bash
# List available backend configs
python generate.py --list

# Generate using local_path from config (e.g. installed Maxima docs)
# Output goes to build/maxima-5.50/
python generate.py maxima-5.50

# Specify custom output directory
python generate.py maxima-5.50 --output-dir ~/qthelp-output/

# Generate from HTML docs at a custom path (overrides config)
python generate.py maxima-5.50 --html-dir /path/to/maxima-html/

# Download and generate in one step (if source_url is configured)
python generate.py python-3.15 --download
```

## Requirements

- Python 3.9+
- `pyyaml` and `beautifulsoup4`: `pip install pyyaml beautifulsoup4`
- Qt's QtHelp generator (`qhelpgenerator`, `qhelpgenerator-qt6`): on most systems, install `qt6-tools-helpgenerators` or `qt6-tools` or `qttools6-dev`.
  The generator also checks `/usr/libexec/qt6/qhelpgenerator` if it is not on
  `PATH`.

## Adding a New Backend Version

1. Copy an existing config from `backends/` as a template
2. Update: `name`, `version`, `namespace`, source location, `toc`, `keywords`
3. Run: `python generate.py your-backend-version`

## Config Structure (backends/*.yaml)

```yaml
name: Python                              # Display name
version: "3.15"                           # Version string
namespace: org.kde.python.3.15            # QtHelp namespace (must be unique)

# Source location (use ONE of these):
local_path: /usr/share/doc/python/html    # Path to locally installed docs
source_url: https://...tar.bz2            # URL to download docs (use with --download)
extract_subdir: python-3.15-docs-html     # Subdirectory after extraction (for archives)

filter_name: Python                       # QtHelp filter name
filter_attributes:                        # Filter attributes
  - Python Documentation
  - "3.15"

keywords:                                 # How to scrape keywords for search
  files:                                  # Index file(s) to parse
    - genindex-all.html
  selector: "a"                           # CSS selector for keyword links
  name_from: text                         # 'text' or 'code' (for <code> tags)

files:                                    # Glob patterns for files to include
  - "*.html"
  - "_static/*"

toc:                                      # Table of contents structure
  - title: "Python 3.15 Documentation"
    ref: "index.html"
    children:
      - title: "Tutorial"
        ref: "tutorial/index.html"
```

### Source Location Priority

1. `--html-dir` CLI argument (highest priority)
2. `local_path` in config file
3. `--download` with `source_url` in config

## Output

Generated files are written to `build/<config-name>/` by default (use `--output-dir` to change):

- `help.qhp` - QtHelp project file
- `help.qhcp` - QtHelp collection project file  
- `help.qch` - Compiled help (upload this)
- `help.qhc` - Help collection (upload this)

The source HTML directory (from `local_path`, `--html-dir`, or downloaded) is read-only — no files are written there.

Upload `help.qhc` and `help.qch` with a screenshot to the [KDE Store](https://store.kde.org/browse?cat=650&ord=latest).

## Styling

Styling is applied at runtime by Cantor's documentation panel — the CSS is injected when pages are displayed, so all documentation (including pre-built Octave files) gets a consistent look without any preprocessing.
