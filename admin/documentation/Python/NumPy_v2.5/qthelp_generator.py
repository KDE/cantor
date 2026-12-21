# File                 : qthelp_generator.py
# Project              : Cantor
# Description          : Generate QtHelp files for NumPy 2.5 documentation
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


VERSION = "2.5"
NAMESPACE = f"org.kde.numpy.{VERSION}"
ROOT_TITLE = f"NumPy {VERSION} Documentation"
HTML_DIR = Path.home() / "Downloads/numpy-2.5-html"
OUTPUT_DIR = Path(__file__).resolve().parent / "build"

SECTIONS = {
    "getting_started": ("Getting Started", "user/absolute_beginners.html"),
    "user": ("User Guide", "user/index.html"),
    "api": ("API Reference", "reference/index.html"),
}
SECTION_DIRS = {
    "getting_started": "user",
    "user": "user",
    "api": "reference",
}


def resolve_href(section_index: str, href: str) -> str:
    path, separator, anchor = href.partition("#")
    if path == "":
        path = section_index
    else:
        path = posixpath.normpath(posixpath.join(posixpath.dirname(section_index), path))
    return f"{path}{separator}{anchor}" if separator else path


def parse_list(list_element, section_index: str) -> list[dict]:
    result = []
    for item in list_element.find_all("li", recursive=False):
        link = item.find("a", href=True, recursive=False)
        if link is None:
            continue

        href = link["href"]
        if href.startswith(("http:", "https:", "mailto:", "#")):
            continue

        node = {
            "title": link.get_text(" ", strip=True),
            "ref": resolve_href(section_index, href),
            "children": [],
        }
        child_list = item.find("ul", recursive=False)
        if child_list is not None:
            node["children"] = parse_list(child_list, section_index)
        result.append(node)
    return result


def parse_wrappers(wrappers, section_index: str) -> list[dict]:
    result = []
    for wrapper in wrappers:
        root_list = wrapper.find("ul", recursive=False)
        if root_list is None:
            continue

        nodes = parse_list(root_list, section_index)
        if not nodes:
            continue

        caption = wrapper.find("p", class_=lambda value: value and "caption" in value)
        if caption is not None:
            result.append(
                {
                    "title": caption.get_text(" ", strip=True),
                    "ref": nodes[0]["ref"],
                    "children": nodes,
                }
            )
        else:
            result.extend(nodes)
    return result


def parse_toc(html_dir: Path, section: str) -> list[dict]:
    if section == "getting_started":
        index_path = html_dir / "user/index.html"
        soup = BeautifulSoup(index_path.read_text(encoding="utf-8"), "html.parser")
        wrappers = soup.find_all("div", class_=lambda value: value and "toctree-wrapper" in value)
        if not wrappers:
            raise RuntimeError(f"Could not find the Getting Started table of contents in {index_path}")
        root_list = wrappers[0].find("ul", recursive=False)
        if root_list is None:
            raise RuntimeError(f"Could not find the Getting Started list in {index_path}")
        return parse_list(root_list, "user/index.html")

    if section == "user":
        index_path = html_dir / "user/index.html"
        soup = BeautifulSoup(index_path.read_text(encoding="utf-8"), "html.parser")
        wrappers = soup.find_all("div", class_=lambda value: value and "toctree-wrapper" in value)
        if len(wrappers) < 2:
            raise RuntimeError(f"Could not find the User Guide table of contents in {index_path}")
        return parse_wrappers(wrappers[1:], "user/index.html")

    if section == "api":
        index_path = html_dir / "reference/index.html"
        soup = BeautifulSoup(index_path.read_text(encoding="utf-8"), "html.parser")
        wrappers = soup.find_all("div", class_=lambda value: value and "toctree-wrapper" in value)
        if not wrappers:
            raise RuntimeError(f"Could not find the API Reference table of contents in {index_path}")
        return parse_wrappers(wrappers, "reference/index.html")

    raise RuntimeError(f"Unknown section: {section}")


def parse_keywords(html_dir: Path, selected_sections: tuple[str, ...]) -> list[tuple[str, str]]:
    index_path = html_dir / "genindex.html"
    soup = BeautifulSoup(index_path.read_text(encoding="utf-8"), "html.parser")
    index_tables = soup.find_all("table", class_=lambda value: value and "indextable" in value)
    if not index_tables:
        raise RuntimeError(f"Could not find the general index in {index_path}")

    allowed_files = set()
    prefixes = []
    html_cache = {}
    for section in selected_sections:
        if section == "getting_started":
            allowed_files.update(
                {
                    "user/whatisnumpy.html",
                    "user/quickstart.html",
                    "user/absolute_beginners.html",
                }
            )
        elif section == "user":
            prefixes.append("user/")
        elif section == "api":
            prefixes.append("reference/")

    keywords = []
    for index_table in index_tables:
        for link in index_table.find_all("a", href=True):
            ref = link["href"]
            file_name = ref.partition("#")[0]
            if file_name not in allowed_files and not file_name.startswith(tuple(prefixes)):
                continue

            target_path = html_dir / file_name
            if not target_path.is_file():
                continue

            separator, anchor = ref.partition("#")[1:]
            if separator and anchor:
                if file_name not in html_cache:
                    html_cache[file_name] = target_path.read_text(encoding="utf-8")
                target_html = html_cache[file_name]
                if f'id="{anchor}"' not in target_html and f'name="{anchor}"' not in target_html:
                    ref = file_name

            name = re.sub(r" ?\([^)]*\)$", "", link.get_text("", strip=True))
            if name:
                keywords.append((name, ref))

    return keywords


def copy_html_files(html_dir: Path, output_dir: Path, selected_sections: tuple[str, ...]) -> None:
    if html_dir == output_dir:
        return

    for source in html_dir.glob("*.html"):
        shutil.copy2(source, output_dir / source.name)

    for directory_name in ("_static", "_sphinx_design_static", "_images"):
        source = html_dir / directory_name
        if source.is_dir():
            shutil.copytree(source, output_dir / directory_name, dirs_exist_ok=True)

    directories = {SECTION_DIRS[section] for section in selected_sections}
    for directory_name in directories:
        source = html_dir / directory_name
        if source.is_dir():
            shutil.copytree(source, output_dir / directory_name, dirs_exist_ok=True)


def clean_html_files(output_dir: Path, selected_sections: tuple[str, ...]) -> None:
    html_files = list(output_dir.glob("*.html"))
    directories = {SECTION_DIRS[section] for section in selected_sections}
    for directory_name in directories:
        html_files.extend((output_dir / directory_name).rglob("*.html"))

    for html_file in html_files:
        soup = BeautifulSoup(html_file.read_text(encoding="utf-8"), "html.parser")
        article = soup.find("article", class_=lambda value: value and "bd-article" in value)
        if article is None:
            continue

        navigation = {}
        prev_next_footer = soup.find(
            "footer",
            class_=lambda value: value and "prev-next-footer" in value,
        )
        if prev_next_footer is not None:
            for link in prev_next_footer.find_all("a", href=True):
                title = link.find(class_="prev-next-title")
                label = "previous" if "left-prev" in link.get("class", []) else "next"
                if title is not None:
                    navigation[label] = (title.get_text(" ", strip=True), link["href"])

        for script in soup.find_all("script"):
            script.decompose()
        for selector in (
            "header",
            "aside",
            "nav",
            "footer",
            ".bd-sidebar",
            ".bd-toc",
            ".bd-header",
            ".bd-footer",
        ):
            for element in soup.select(selector):
                element.decompose()

        article.extract()
        body = soup.find("body")
        if body is None:
            raise RuntimeError(f"Could not find the body in {html_file}")
        body.clear()
        body.append(article)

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
    toc_nodes: dict[str, list[dict]],
    keywords: list[tuple[str, str]],
) -> Path:
    root = ET.Element("QtHelpProject", {"version": "1.0"})
    ET.SubElement(root, "namespace").text = NAMESPACE
    ET.SubElement(root, "virtualFolder").text = "doc"

    custom_filter = ET.SubElement(root, "customFilter", {"name": "NumPy"})
    ET.SubElement(custom_filter, "filterAttribute").text = "NumPy Documentation"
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
    for pattern in (
        "*.html",
        "_static/*",
        "_static/favicon/*",
        "_static/index-images/*",
        "_static/scipy-mathjax/config/*",
        "_static/scipy-mathjax/extensions/*",
        "_static/scipy-mathjax/jax/element/mml/*",
        "_static/scipy-mathjax/jax/input/TeX/*",
        "_static/scipy-mathjax/jax/output/CommonHTML/*",
        "_static/scipy-mathjax/jax/output/PlainSource/*",
        "_static/scipy-mathjax/jax/output/PreviewHTML/*",
        "_static/scipy-mathjax/jax/output/SVG/*",
        "_static/scripts/*",
        "_static/styles/*",
        "_static/vendor/fontawesome/webfonts/*",
        "_sphinx_design_static/*",
        "_images/*",
        "user/*",
        "reference/*",
        "reference/c-api/*",
        "reference/generated/*",
        "reference/random/*",
        "reference/simd/*",
    ):
        ET.SubElement(files, "file").text = pattern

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
        description="Generate QtHelp files for selected NumPy 2.5 documentation sections"
    )
    parser.add_argument(
        "--html-dir",
        type=Path,
        default=HTML_DIR,
        help="NumPy 2.5 HTML documentation directory",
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
        help="Documentation sections to include (default: all three)",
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
        section: parse_toc(html_dir, section)
        for section in selected_sections
    }
    keywords = parse_keywords(html_dir, selected_sections)
    write_qhp(output_dir, selected_sections, toc_nodes, keywords)
    write_qhcp(output_dir)

    if not args.skip_compile:
        compile_qthelp(output_dir)


if __name__ == "__main__":
    main()
