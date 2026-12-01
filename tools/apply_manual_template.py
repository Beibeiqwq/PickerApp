from __future__ import annotations

import argparse
import re
import zipfile
from pathlib import Path


def read_part(zf: zipfile.ZipFile, name: str) -> str:
    return zf.read(name).decode("utf-8")


def update_header_text(xml: str, software_name: str, version: str) -> str:
    system = "\u7cfb\u7edf"
    code = "\u4ee3\u7801"
    # The sample splits the placeholder name across two text runs.
    xml = re.sub(
        r"(<w:t[^>]*>)(?:X|x){3,}(</w:t>[\s\S]{0,240}?<w:t>)" + system + r"(</w:t>)",
        rf"\1{software_name}\2\3",
        xml,
        count=1,
    )
    xml = re.sub(r"(?:X|x){3,}" + system, software_name, xml)
    xml = re.sub(r"\sV1\.0\s+" + code, f" {version}    {code}", xml)
    return xml


def apply_template(input_docx: Path, output_docx: Path, template_docx: Path, software_name: str, version: str) -> None:
    with zipfile.ZipFile(template_docx, "r") as templ, zipfile.ZipFile(input_docx, "r") as src:
        source_items = [(item, src.read(item.filename)) for item in src.infolist()]
        document = read_part(src, "word/document.xml")
        # Map the styles used by the generated manual to the template's style IDs.
        document = document.replace('w:pStyle w:val="Heading1"', 'w:pStyle w:val="2"')
        document = document.replace('w:pStyle w:val="Heading2"', 'w:pStyle w:val="4"')
        document = document.replace('w:tblStyle w:val="TableGrid"', 'w:tblStyle w:val="41"')
        # Template styles define fonts, size, color, and paragraph rhythm.
        document = re.sub(r"<w:rPr>[\s\S]*?</w:rPr>", "", document)
        source_sect = re.search(r"<w:sectPr[\s\S]*?</w:sectPr>", document)
        template_doc = read_part(templ, "word/document.xml")
        template_sect = re.search(r"<w:sectPr[\s\S]*?</w:sectPr>", template_doc)
        if not source_sect or not template_sect:
            raise RuntimeError("missing section properties")
        sect = template_sect.group(0).replace('r:id="rId4"', 'r:id="rId11"')
        sect = sect.replace('r:id="rId3"', 'r:id="rId9"').replace('r:id="rId5"', 'r:id="rId10"')
        document = document.replace(source_sect.group(0), sect, 1)

        header1 = update_header_text(read_part(templ, "word/header1.xml"), software_name, version)
        header2 = update_header_text(read_part(templ, "word/header2.xml"), software_name, version)
        footer = read_part(templ, "word/footer1.xml")
        rels = read_part(src, "word/_rels/document.xml.rels")
        if 'Target="header2.xml"' not in rels:
            rels = rels.replace(
                "</Relationships>",
                '<Relationship Id="rId11" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/header" Target="header2.xml"/></Relationships>',
            )
        content_types = read_part(src, "[Content_Types].xml")
        if "/word/header2.xml" not in content_types:
            content_types = content_types.replace(
                "</Types>",
                '<Override PartName="/word/header2.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.header+xml"/></Types>',
            )
        replacement = {
            "word/document.xml": document.encode("utf-8"),
            "word/styles.xml": templ.read("word/styles.xml"),
            "word/numbering.xml": templ.read("word/numbering.xml"),
            "word/theme/theme1.xml": templ.read("word/theme/theme1.xml"),
            "word/fontTable.xml": templ.read("word/fontTable.xml"),
            "word/settings.xml": templ.read("word/settings.xml"),
            "word/header1.xml": header1.encode("utf-8"),
            "word/header2.xml": header2.encode("utf-8"),
            "word/footer1.xml": footer.encode("utf-8"),
            "word/_rels/document.xml.rels": rels.encode("utf-8"),
            "[Content_Types].xml": content_types.encode("utf-8"),
        }
        tmp = output_docx.with_suffix(output_docx.suffix + ".tmp")
        with zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED) as dst:
            names = {item.filename for item, _ in source_items}
            for item, data in source_items:
                dst.writestr(item, replacement.get(item.filename, data))
            if "word/header2.xml" not in names:
                dst.writestr("word/header2.xml", replacement["word/header2.xml"])
    tmp.replace(output_docx)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--template", required=True, type=Path)
    parser.add_argument("--software-name", required=True)
    parser.add_argument("--version", required=True)
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    apply_template(args.input, args.output, args.template, args.software_name, args.version)
    print(f"OK {args.output}")


if __name__ == "__main__":
    main()
