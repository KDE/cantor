#!/usr/bin/env python3
"""
Unified QtHelp generator for Cantor documentation.

Usage:
    python generate.py <backend-version>     # e.g. python generate.py maxima-5.47
    python generate.py <backend-version> --download  # also download from source
    python generate.py --list                # list available configs

Configs live in backends/*.yaml
"""

import argparse
import os
import re
import shutil
import subprocess
import sys
import tarfile
import zipfile
from pathlib import Path
from urllib.request import urlretrieve

import yaml
from bs4 import BeautifulSoup


SCRIPT_DIR = Path(__file__).parent
BACKENDS_DIR = SCRIPT_DIR / "backends"
BUILD_DIR = SCRIPT_DIR / "build"


def load_config(name: str) -> dict:
    """Load a backend config by name (e.g. 'maxima-5.47')."""
    config_path = BACKENDS_DIR / f"{name}.yaml"
    if not config_path.exists():
        available = [f.stem for f in BACKENDS_DIR.glob("*.yaml")]
        print(f"Error: Config '{name}' not found.")
        print(f"Available: {', '.join(sorted(available)) or 'none'}")
        sys.exit(1)
    with open(config_path) as f:
        return yaml.safe_load(f)


def list_configs():
    """List all available backend configs."""
    if not BACKENDS_DIR.exists():
        print("No backends/ directory. Create configs in backends/*.yaml")
        return
    configs = sorted(f.stem for f in BACKENDS_DIR.glob("*.yaml"))
    if configs:
        print("Available configs:")
        for c in configs:
            print(f"  {c}")
    else:
        print("No configs found in backends/")


def download_source(config: dict, work_dir: Path):
    """Download and extract documentation source."""
    url = config.get("source_url")
    if not url:
        print("No source_url in config, skipping download")
        return

    print(f"Downloading from {url}")
    filename = url.split("/")[-1]
    download_path = work_dir / filename
    urlretrieve(url, download_path)

    # Extract based on extension
    if filename.endswith((".tar.bz2", ".tar.gz", ".tgz")):
        print(f"Extracting {filename}")
        with tarfile.open(download_path) as tar:
            tar.extractall(work_dir)
    elif filename.endswith(".zip"):
        print(f"Extracting {filename}")
        with zipfile.ZipFile(download_path) as z:
            z.extractall(work_dir)
    else:
        print(f"Downloaded {filename} (not an archive, no extraction)")

    download_path.unlink()  # clean up archive


def scrape_keywords(html_dir: Path, config: dict) -> list[tuple[str, str]]:
    """Extract keywords from index file(s) based on config rules."""
    keywords = []
    index_config = config.get("keywords", {})
    index_files = index_config.get("files", [])
    selector = index_config.get("selector", "a")
    name_attr = index_config.get("name_from", "text")  # 'text' or 'code'

    for index_file in index_files:
        index_path = html_dir / index_file
        if not index_path.exists():
            print(f"Warning: Index file {index_file} not found")
            continue

        with open(index_path, "r", encoding="utf-8", errors="replace") as f:
            soup = BeautifulSoup(f, "html.parser")

        for elem in soup.select(selector):
            href = elem.get("href")
            if not href:
                continue

            # Get keyword name
            if name_attr == "code":
                code = elem.find("code")
                name = code.text if code else elem.text
            else:
                name = elem.text

            # Clean up
            name = name.replace("<", "").replace("&", "").strip()
            name = re.sub(r" ?\([^)]+\)", "", name)  # remove parentheses

            if name and href:
                keywords.append((name, href))

    return keywords


def generate_toc_xml(toc: list, indent: int = 3) -> str:
    """Generate TOC XML from config structure."""
    lines = []
    prefix = "    " * indent

    for item in toc:
        if isinstance(item, dict):
            title = item.get("title", "")
            ref = item.get("ref", "")
            children = item.get("children", [])

            if children:
                lines.append(f'{prefix}<section title="{title}" ref="{ref}">')
                lines.append(generate_toc_xml(children, indent + 1))
                lines.append(f'{prefix}</section>')
            else:
                lines.append(f'{prefix}<section title="{title}" ref="{ref}"></section>')

    return "\n".join(lines)


def generate_qhp(config: dict, keywords: list[tuple[str, str]], output_path: Path, html_dir: Path):
    """Generate the .qhp file with absolute paths to source files."""
    namespace = config["namespace"]
    filter_name = config.get("filter_name", config["name"])
    filter_attrs = config.get("filter_attributes", [filter_name, config.get("version", "")])
    toc = config.get("toc", [])
    file_patterns = config.get("files", ["*.html"])

    # Use absolute path to html_dir so qhelpgenerator finds the files
    html_dir_abs = html_dir.resolve()

    toc_xml = generate_toc_xml(toc)
    keywords_xml = "\n".join(
        f'            <keyword name="{name}" ref="{ref}"/>'
        for name, ref in keywords
    )
    # Prepend absolute path to file patterns
    files_xml = "\n".join(
        f'            <file>{html_dir_abs}/{pattern}</file>'
        for pattern in file_patterns
    )
    filter_attrs_xml = "\n".join(
        f'        <filterAttribute>{attr}</filterAttribute>'
        for attr in filter_attrs
    )

    qhp_content = f'''<?xml version="1.0" encoding="UTF-8"?>
<QtHelpProject version="1.0">
    <namespace>{namespace}</namespace>
    <virtualFolder>doc</virtualFolder>

    <customFilter name="{filter_name}">
{filter_attrs_xml}
    </customFilter>

    <filterSection>
        <toc>
{toc_xml}
        </toc>
        <keywords>
{keywords_xml}
        </keywords>
        <files>
{files_xml}
        </files>
    </filterSection>
</QtHelpProject>
'''

    with open(output_path, "w", encoding="utf-8") as f:
        f.write(qhp_content)


def generate_qhcp(output_path: Path):
    """Generate the .qhcp file."""
    qhcp_content = '''<?xml version="1.0" encoding="utf-8"?>
<QHelpCollectionProject version="1.0">
    <docFiles>
        <generate>
            <file>
                <input>help.qhp</input>
                <output>help.qch</output>
            </file>
        </generate>
        <register>
            <file>help.qch</file>
        </register>
    </docFiles>
</QHelpCollectionProject>
'''

    with open(output_path, "w", encoding="utf-8") as f:
        f.write(qhcp_content)


def run_qhelpgenerator(output_dir: Path):
    """Run qhelpgenerator to produce final .qhc/.qch files."""
    qhp_path = output_dir / "help.qhp"
    qhc_path = output_dir / "help.qhc"
    executable = next(
        (
            path
            for name in (
                "qhelpgenerator",
                "qhelpgenerator-qt6",
                "qhelpgenerator6",
                "/usr/libexec/qt6/qhelpgenerator",
            )
            if (path := shutil.which(name))
        ),
        None,
    )
    if not executable:
        raise SystemExit(
            "Error: Could not find qhelpgenerator. Install Qt's QtHelp tools "
            "(for example, qt6-tools or qttools6-dev) and ensure the executable "
            "is on PATH."
        )

    print("Running qhelpgenerator...")
    result = subprocess.run(
        [executable, str(qhp_path), "-o", str(qhc_path)],
        capture_output=True,
        text=True
    )

    if result.returncode != 0:
        print(f"qhelpgenerator failed: {result.stderr}")
        sys.exit(1)

    print(f"Generated: {qhc_path}")


def main():
    parser = argparse.ArgumentParser(description="Generate QtHelp files for Cantor")
    parser.add_argument("config", nargs="?", help="Backend config name (e.g. maxima-5.47)")
    parser.add_argument("--download", action="store_true", help="Download source docs")
    parser.add_argument("--list", action="store_true", help="List available configs")
    parser.add_argument("--html-dir", help="Path to existing HTML docs (skips download)")
    parser.add_argument("--output-dir", help="Output directory (default: build/<config>)")
    args = parser.parse_args()

    if args.list:
        list_configs()
        return

    if not args.config:
        parser.print_help()
        return

    config = load_config(args.config)

    # Some backends ship pre-built QtHelp (e.g. Octave)
    if config.get("skip_generation"):
        print(f"{config['name']} {config.get('version', '')} ships pre-built QtHelp files.")
        print("See the config file for download instructions:")
        print(f"  {BACKENDS_DIR / args.config}.yaml")
        return

    print(f"Generating QtHelp for {config['name']} {config.get('version', '')}")

    # Setup directories
    output_dir = Path(args.output_dir) if args.output_dir else BUILD_DIR / args.config
    output_dir.mkdir(parents=True, exist_ok=True)

    # Determine HTML source directory (priority: CLI arg > config local_path > download)
    if args.html_dir:
        html_dir = Path(args.html_dir).expanduser()
    elif config.get("local_path"):
        html_dir = Path(config["local_path"]).expanduser()
        print(f"Using local path from config: {html_dir}")
    else:
        html_dir = output_dir
        if args.download:
            download_source(config, output_dir)
            # Handle nested directory from archives
            extract_subdir = config.get("extract_subdir")
            if extract_subdir:
                html_dir = output_dir / extract_subdir

    if not html_dir.exists():
        print(f"Error: HTML directory {html_dir} not found")
        if config.get("local_path"):
            print(f"Check the 'local_path' setting in the config file")
        else:
            print("Either use --download, --html-dir, or set 'local_path' in the config")
        sys.exit(1)

    # Scrape keywords
    print("Scraping keywords...")
    keywords = scrape_keywords(html_dir, config)
    print(f"Found {len(keywords)} keywords")

    # Generate QtHelp project files in output_dir
    generate_qhp(config, keywords, output_dir / "help.qhp", html_dir)
    generate_qhcp(output_dir / "help.qhcp")

    # Run qhelpgenerator
    run_qhelpgenerator(output_dir)

    print(f"\nDone! Output in: {output_dir}")
    print("Files ready for upload to KDE Store:")
    print(f"  - {output_dir / 'help.qhc'}")
    print(f"  - {output_dir / 'help.qch'}")


if __name__ == "__main__":
    main()
