# File                 : qthelp_generator.py
# Project              : Cantor
# Description          : Generate QtHelp files for Python 3.14 documentation
# --------------------------------------------------------------------
# SPDX-FileCopyrightText: 2026 Alexander Semke <alexander.semke@web.de>
# SPDX-License-Identifier: GPL-2.0-or-later

import argparse
import posixpath
import re
import shutil
import subprocess
import xml.etree.ElementTree as ET
from pathlib import Path

from bs4 import BeautifulSoup


VERSION = "3.14.11"
NAMESPACE = f"org.kde.python.{VERSION}"
ROOT_TITLE = f"Python {VERSION} Documentation"
HTML_DIR = Path(__file__).resolve().parent.parent / "python-3.14-docs-html"
OUTPUT_DIR = Path(__file__).resolve().parent / "build"

SECTIONS = {
    "tutorial": ("Tutorial", "tutorial/index.html"),
    "builtins": ("Built-ins reference", "builtins/index.html"),
    "library": ("Library reference", "library/index.html"),
    "reference": ("Language reference", "reference/index.html"),
}


def resolve_href(section_index: str, href: str) -> str:
    path, separator, anchor = href.partition("#")
    if path == "":
        path = section_index
    else:
        path = posixpath.normpath(posixpath.join(posixpath.dirname(section_index), path))
    return f"{path}{separator}{anchor}" if separator else path


def parse_toc(html_dir: Path, section_index: str) -> list[dict]:
    index_path = html_dir / section_index
    soup = BeautifulSoup(index_path.read_text(encoding="utf-8"), "html.parser")
    wrapper = soup.find("div", class_=lambda value: value and "toctree-wrapper" in value)
    root_list = wrapper.find("ul", recursive=False) if wrapper else None
    if root_list is None:
        raise RuntimeError(f"Could not find the table of contents in {index_path}")

    def parse_list(list_element) -> list[dict]:
        result = []
        for item in list_element.find_all("li", recursive=False):
            link = item.find("a", href=True, recursive=False)
            if link is None:
                raise RuntimeError(f"Table-of-contents item has no link: {item}")

            node = {
                "title": link.get_text(" ", strip=True),
                "ref": resolve_href(section_index, link["href"]),
                "children": [],
            }
            child_list = item.find("ul", recursive=False)
            if child_list is not None:
                node["children"] = parse_list(child_list)
            result.append(node)
        return result

    return parse_list(root_list)


def parse_keywords(html_dir: Path, selected_sections: tuple[str, ...]) -> list[tuple[str, str]]:
    index_path = html_dir / "genindex-all.html"
    soup = BeautifulSoup(index_path.read_text(encoding="utf-8"), "html.parser")
    index_table = soup.find("table", class_=lambda value: value and "indextable" in value)
    if index_table is None:
        raise RuntimeError(f"Could not find the general index in {index_path}")

    prefixes = tuple(f"{section}/" for section in selected_sections)
    keywords = []

    for link in index_table.find_all("a", href=True):
        ref = link["href"]
        if not ref.startswith(prefixes):
            continue

        name = re.sub(r" ?\([^)]*\)$", "", link.get_text("", strip=True))
        if name:
            keywords.append((name, ref))

    if not keywords:
        raise RuntimeError(f"Could not find keywords for {selected_sections}")
    return keywords


def copy_html_files(html_dir: Path, output_dir: Path, selected_sections: tuple[str, ...]) -> None:
    if html_dir == output_dir:
        return

    for source in html_dir.glob("*.html"):
        shutil.copy2(source, output_dir / source.name)

    for directory_name in ("_static", "_images", "_sources", "_downloads"):
        source = html_dir / directory_name
        if source.is_dir():
            shutil.copytree(source, output_dir / directory_name, dirs_exist_ok=True)

    for section in selected_sections:
        source = html_dir / section
        if source.is_dir():
            shutil.copytree(source, output_dir / section, dirs_exist_ok=True)


def clean_html_files(output_dir: Path, selected_sections: tuple[str, ...]) -> None:
    html_files = list(output_dir.glob("*.html"))
    for section in selected_sections:
        html_files.extend((output_dir / section).glob("*.html"))

    for html_file in html_files:
        soup = BeautifulSoup(html_file.read_text(encoding="utf-8"), "html.parser")
        body = soup.find("body")
        body_content = body.find("div", class_="body") if body else None
        if body_content is None:
            continue

        navigation = {}
        sidebar = soup.find("div", class_="sphinxsidebar")
        if sidebar is not None:
            for heading in sidebar.find_all("h4"):
                label = heading.get_text(" ", strip=True).lower()
                if label not in ("previous topic", "next topic"):
                    continue
                link = heading.parent.find("a", href=True)
                if link is not None:
                    key = "previous" if label == "previous topic" else "next"
                    navigation[key] = (link.get_text(" ", strip=True), link["href"])

        for link in soup.select(".related a[accesskey]"):
            accesskey = link.get("accesskey", "")
            if isinstance(accesskey, list):
                accesskey = accesskey[0] if accesskey else ""
            key = accesskey.lower()
            if key not in ("p", "n") or key == "p" and "previous" in navigation:
                continue
            if key == "n" and "next" in navigation:
                continue
            label = "previous" if key == "p" else "next"
            title = link.get("title") or link.get_text(" ", strip=True)
            navigation[label] = (title, link["href"])

        for selector in (".mobile-nav", ".related", ".sphinxsidebar", ".footer"):
            for element in soup.select(selector):
                element.decompose()

        for script in soup.find_all("script"):
            script.decompose()

        body_content.extract()
        body.clear()
        body.append(body_content)

        if navigation:
            footer = soup.new_tag("div", attrs={"class": "footer"})
            paragraph = soup.new_tag("p")
            for label in ("previous", "next"):
                if label not in navigation:
                    continue
                title, href = navigation[label]
                link = soup.new_tag("a", href=href)
                link.string = f"{label.capitalize()}: {title}"
                paragraph.append(link)
                paragraph.append(" ")
            footer.append(paragraph)
            body.append(footer)

        html_file.write_text(str(soup), encoding="utf-8")


def add_toc_sections(parent: ET.Element, nodes: list[dict]) -> None:
    for node in nodes:
        section = ET.SubElement(
            parent,
            "section",
            {"title": node["title"], "ref": node["ref"]},
        )
        add_toc_sections(section, node["children"])


def write_qhp(
    output_dir: Path,
    selected_sections: tuple[str, ...],
    toc_nodes: list[dict],
    keywords: list[tuple[str, str]],
) -> Path:
    root = ET.Element("QtHelpProject", {"version": "1.0"})
    ET.SubElement(root, "namespace").text = NAMESPACE
    ET.SubElement(root, "virtualFolder").text = "doc"

    custom_filter = ET.SubElement(root, "customFilter", {"name": "Python"})
    ET.SubElement(custom_filter, "filterAttribute").text = "Python Documentation"
    ET.SubElement(custom_filter, "filterAttribute").text = VERSION

    filter_section = ET.SubElement(root, "filterSection")
    toc = ET.SubElement(filter_section, "toc")
    root_section = ET.SubElement(
        toc,
        "section",
        {
            "title": ROOT_TITLE,
            "ref": SECTIONS[selected_sections[0]][1],
        },
    )

    for section in selected_sections:
        title, ref = SECTIONS[section]
        section_element = ET.SubElement(
            root_section,
            "section",
            {"title": title, "ref": ref},
        )
        add_toc_sections(section_element, toc_nodes[section])

    keyword_element = ET.SubElement(filter_section, "keywords")
    for name, ref in keywords:
        ET.SubElement(keyword_element, "keyword", {"name": name, "ref": ref})

    files = ET.SubElement(filter_section, "files")
    for pattern in ("*.html", "_static/*", "_images/*", "_downloads/*/*"):
        ET.SubElement(files, "file").text = pattern
    for section in selected_sections:
        ET.SubElement(files, "file").text = f"{section}/*.html"

    ET.indent(root, space="    ")
    output_path = output_dir / "help.qhp"
    ET.ElementTree(root).write(output_path, encoding="UTF-8", xml_declaration=True)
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
        description="Generate QtHelp files for selected Python 3.14 documentation sections"
    )
    parser.add_argument(
        "--html-dir",
        type=Path,
        default=HTML_DIR,
        help="Python 3.14 HTML documentation directory",
    )
    parser.add_argument(
        "--output-dir",
        type=Path,
        default=OUTPUT_DIR,
        help="Dedicated output directory for generated QtHelp files",
    )
    parser.add_argument(
        "--sections",
        nargs="+",
        choices=tuple(SECTIONS),
        default=tuple(SECTIONS),
        help="Documentation sections to include (default: all four)",
    )
    parser.add_argument(
        "--skip-compile",
        action="store_true",
        help="Write project files without compiling help.qhc",
    )
    args = parser.parse_args()

    html_dir = args.html_dir.resolve()
    output_dir = args.output_dir.resolve()
    selected_sections = tuple(dict.fromkeys(args.sections))
    output_dir.mkdir(parents=True, exist_ok=True)

    copy_html_files(html_dir, output_dir, selected_sections)
    clean_html_files(output_dir, selected_sections)
    toc_nodes = {
        section: parse_toc(html_dir, SECTIONS[section][1])
        for section in selected_sections
    }
    keywords = parse_keywords(html_dir, selected_sections)
    write_qhp(output_dir, selected_sections, toc_nodes, keywords)
    write_qhcp(output_dir)

    if not args.skip_compile:
        compile_qthelp(output_dir)


if __name__ == "__main__":
    main()
