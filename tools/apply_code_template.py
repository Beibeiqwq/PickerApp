from __future__ import annotations

import argparse
import re
import zipfile
from pathlib import Path


NS = "http://schemas.openxmlformats.org/wordprocessingml/2006/main"


def read_part(zf: zipfile.ZipFile, name: str) -> str:
    return zf.read(name).decode("utf-8")


def replace_all_runs(document_xml: str, template_document_xml: str) -> str:
    first_p = re.search(r"<w:p(?:\s[^>]*)?>[\s\S]*?</w:p>", template_document_xml)
    if not first_p:
        raise RuntimeError("template has no paragraph")
    template_p = first_p.group(0)
    template_ppr = re.search(r"<w:pPr>[\s\S]*?</w:pPr>", template_p)
    template_rpr = re.search(r"<w:rPr>[\s\S]*?</w:rPr>", template_p)
    if not template_ppr or not template_rpr:
        raise RuntimeError("template paragraph formatting is incomplete")

    def patch_paragraph(match: re.Match[str]) -> str:
        p = match.group(0)
        p = re.sub(r"<w:pPr>[\s\S]*?</w:pPr>", template_ppr.group(0), p, count=1)
        p = re.sub(r"<w:rPr>[\s\S]*?</w:rPr>", template_rpr.group(0), p)
        return p

    return re.sub(r"<w:p(?:\s[^>]*)?>[\s\S]*?</w:p>", patch_paragraph, document_xml)


def template_section(document_xml: str, template_document_xml: str) -> str:
    source = re.search(r"<w:sectPr[\s\S]*?</w:sectPr>", document_xml)
    templ = re.search(r"<w:sectPr[\s\S]*?</w:sectPr>", template_document_xml)
    if not source or not templ:
        raise RuntimeError("missing section properties")
    # Keep the generated package relationship IDs while adopting the template's section layout.
    sect = templ.group(0).replace('r:id="rId4"', 'r:id="rId11"')
    sect = sect.replace('r:id="rId3"', 'r:id="rId9"').replace('r:id="rId5"', 'r:id="rId10"')
    return document_xml.replace(source.group(0), sect, 1)


def update_header_text(xml: str, software_name: str, version: str) -> str:
    system = "\u7cfb\u7edf"
    code = "\u4ee3\u7801"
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
        template_document = read_part(templ, "word/document.xml")
        document = replace_all_runs(read_part(src, "word/document.xml"), template_document)
        document = template_section(document, template_document)
        header1 = update_header_text(read_part(templ, "word/header1.xml"), software_name, version)
        header2 = update_header_text(read_part(templ, "word/header2.xml"), software_name, version)
        footer = read_part(templ, "word/footer1.xml")
        rels = read_part(src, "word/_rels/document.xml.rels")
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

        template_parts = {
            "word/styles.xml": templ.read("word/styles.xml"),
            "word/numbering.xml": templ.read("word/numbering.xml"),
            "word/theme/theme1.xml": templ.read("word/theme/theme1.xml"),
            "word/fontTable.xml": templ.read("word/fontTable.xml"),
            "word/settings.xml": templ.read("word/settings.xml"),
            "word/header1.xml": header1.encode("utf-8"),
            "word/header2.xml": header2.encode("utf-8"),
            "word/footer1.xml": footer.encode("utf-8"),
            "word/document.xml": document.encode("utf-8"),
            "word/_rels/document.xml.rels": rels.encode("utf-8"),
            "[Content_Types].xml": content_types.encode("utf-8"),
        }
        output_docx.parent.mkdir(parents=True, exist_ok=True)
        tmp = output_docx.with_suffix(output_docx.suffix + ".tmp")
        with zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED) as dst:
            for item, data in source_items:
                if item.filename in template_parts:
                    dst.writestr(item, template_parts[item.filename])
                else:
                    dst.writestr(item, data)
            if "word/header2.xml" not in {i.filename for i, _ in source_items}:
                dst.writestr("word/header2.xml", template_parts["word/header2.xml"])
        pending_output = tmp
    pending_output.replace(output_docx)


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--template", required=True, type=Path)
    parser.add_argument("--software-name", required=True)
    parser.add_argument("--version", required=True)
    parser.add_argument("inputs", nargs="+", type=Path)
    args = parser.parse_args()
    for path in args.inputs:
        apply_template(path, path, args.template, args.software_name, args.version)
        print(f"OK {path}")


if __name__ == "__main__":
    main()
