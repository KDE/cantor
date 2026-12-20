# File                 : qthelp_generator.py
# Project              : Cantor
# Description          : Generate QtHelp files for Maxima 5.50
# --------------------------------------------------------------------
# SPDX-FileCopyrightText: 2026 Alexander Semke <alexander.semke@web.de>
# SPDX-License-Identifier: GPL-2.0-or-later

# Key 5.50 structure changes compared to previous versions:
# * Named HTML files instead of numbered maxima_*.html files
# * Complete nested TOC parsed from index.html
# * Keywords parsed from Function-and-Variable-Index.html
# * Source HTML/CSS copied to the output directory before compiling. That copy is necessary when generating QtHelp from /usr/share/... because qhelpgenerator resolves referenced files relative to the output directory.

import argparse
import re
import shutil
import subprocess
import xml.etree.ElementTree as ET
from pathlib import Path

from bs4 import BeautifulSoup


VERSION = "5.50"
NAMESPACE = f"org.kde.maxima.{VERSION}"
ROOT_TITLE = f"Maxima Documentation {VERSION}"
HTML_DIR = Path("/usr/share/maxima/5.50.0/doc/html")

def parse_toc(html_dir: Path) -> list[dict]:
    index_path = html_dir / "index.html"
    soup = BeautifulSoup(index_path.read_text(encoding="utf-8"), "html.parser")
    contents = soup.find("div", id="SEC_Contents")
    if contents is None:
        raise RuntimeError(f"Could not find the table of contents in {index_path}")

    contents_box = contents.find("div", class_="contents")
    root_list = contents_box.find("ul", recursive=False) if contents_box else None
    if root_list is None:
        raise RuntimeError(f"Could not find the table-of-contents list in {index_path}")

    def parse_list(list_element) -> list[dict]:
        result = []
        for item in list_element.find_all("li", recursive=False):
            link = item.find("a", href=True, recursive=False)
            if link is None:
                raise RuntimeError(f"Table-of-contents item has no link: {item}")

            node = {
                "title": link.get_text(" ", strip=True),
                "ref": link["href"],
                "children": [],
            }
            child_list = item.find("ul", recursive=False)
            if child_list is not None:
                node["children"] = parse_list(child_list)
            result.append(node)
        return result

    return parse_list(root_list)


def parse_keywords(html_dir: Path) -> list[tuple[str, str]]:
    index_path = html_dir / "Function-and-Variable-Index.html"
    soup = BeautifulSoup(index_path.read_text(encoding="utf-8"), "html.parser")
    keywords = []

    for entry in soup.find_all("td", class_="printindex-index-entry"):
        link = entry.find("a", href=True)
        if link is None:
            continue

        name = link.get_text("", strip=True)
        name = re.sub(r" ?\([^)]+\)", "", name)
        keywords.append((name, link["href"]))

    if not keywords:
        raise RuntimeError(f"Could not find keywords in {index_path}")
    return keywords


def copy_html_files(html_dir: Path, output_dir: Path) -> None:
    if html_dir == output_dir:
        return

    for source in html_dir.glob("*.html"):
        shutil.copy2(source, output_dir / source.name)

    for source in html_dir.glob("*.css"):
        shutil.copy2(source, output_dir / source.name)

    figures_dir = html_dir / "figures"
    if figures_dir.is_dir():
        shutil.copytree(figures_dir, output_dir / "figures", dirs_exist_ok=True)


def add_toc_sections(parent: ET.Element, nodes: list[dict]) -> None:
    for node in nodes:
        section = ET.SubElement(
            parent,
            "section",
            {"title": node["title"], "ref": node["ref"]},
        )
        add_toc_sections(section, node["children"])


def write_qhp(output_dir: Path, toc_nodes: list[dict], keywords: list[tuple[str, str]]) -> Path:
    root = ET.Element("QtHelpProject", {"version": "1.0"})
    ET.SubElement(root, "namespace").text = NAMESPACE
    ET.SubElement(root, "virtualFolder").text = "doc"

    custom_filter = ET.SubElement(root, "customFilter", {"name": "Maxima"})
    ET.SubElement(custom_filter, "filterAttribute").text = "Maxima Documentation"
    ET.SubElement(custom_filter, "filterAttribute").text = f"Maxima {VERSION}"

    filter_section = ET.SubElement(root, "filterSection")
    toc = ET.SubElement(filter_section, "toc")
    root_section = ET.SubElement(
        toc,
        "section",
        {"title": ROOT_TITLE, "ref": "index.html"},
    )
    add_toc_sections(root_section, toc_nodes)

    keyword_element = ET.SubElement(filter_section, "keywords")
    for name, ref in keywords:
        ET.SubElement(keyword_element, "keyword", {"name": name, "ref": ref})

    files = ET.SubElement(filter_section, "files")
    for pattern in ("*.html", "figures/*.gif", "figures/*.png", "figures/*.svg"):
        ET.SubElement(files, "file").text = pattern
    ET.SubElement(files, "file").text = "*.css"

    ET.indent(root, space="    ")
    tree = ET.ElementTree(root)
    output_path = output_dir / "help.qhp"
    tree.write(output_path, encoding="UTF-8", xml_declaration=True)
    return output_path


def write_qhcp(output_dir: Path) -> Path:
    root = ET.Element("QHelpCollectionProject", {"version": "1.0"})
    doc_files = ET.SubElement(root, "docFiles")
    generate = ET.SubElement(doc_files, "generate")
    generate_file = ET.SubElement(generate, "file")
    ET.SubElement(generate_file, "input").text = "help.qhp"
    ET.SubElement(generate_file, "output").text = "help.qch"

    register = ET.SubElement(doc_files, "register")
    ET.SubElement(register, "file").text = "help.qch"

    ET.indent(root, space="    ")
    output_path = output_dir / "help.qhcp"
    ET.ElementTree(root).write(output_path, encoding="UTF-8", xml_declaration=True)
    return output_path


def compile_qthelp(output_dir: Path) -> None:
    generator = shutil.which("qhelpgenerator")
    if generator is None:
        raise RuntimeError("qhelpgenerator was not found in PATH")

    subprocess.run(
        [generator, "help.qhcp", "-o", "help.qhc"],
        cwd=output_dir,
        check=True,
    )


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Generate QtHelp files for the Maxima documentation"
    )
    parser.add_argument(
        "--html-dir",
        type=Path,
        default=HTML_DIR,
        help="Maxima HTML documentation directory",
    )
    parser.add_argument(
        "--output-dir",
        type=Path,
        default=Path.cwd(),
        help="Directory for generated help.qhp and help.qhcp files",
    )
    parser.add_argument(
        "--skip-compile",
        action="store_true",
        help="Write project files without compiling help.qhc",
    )
    args = parser.parse_args()

    html_dir = args.html_dir.resolve()
    output_dir = args.output_dir.resolve()
    output_dir.mkdir(parents=True, exist_ok=True)

    copy_html_files(html_dir, output_dir)
    toc_nodes = parse_toc(html_dir)
    keywords = parse_keywords(html_dir)
    write_qhp(output_dir, toc_nodes, keywords)
    write_qhcp(output_dir)

    if not args.skip_compile:
        compile_qthelp(output_dir)


if __name__ == "__main__":
    main()
