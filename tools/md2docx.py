#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
md2docx.py -- 把 docs/项目说明.md 转成 Word 报告

只实现本工程用到的 Markdown 子集:
  # / ## / ### 标题, 段落, - 列表, | 表格 |, ![alt](path) 图片, **粗体**, `代码`, ---
用法: python tools/md2docx.py
"""
import os
import re
import sys

import docx
from docx.shared import Pt, Cm, RGBColor
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.enum.table import WD_TABLE_ALIGNMENT
from docx.oxml.ns import qn
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DOCS = os.path.join(ROOT, 'docs')
MD = os.path.join(DOCS, '项目说明.md')
OUT = os.path.join(DOCS, '上机报告.docx')
IMG_TMP = os.path.join(DOCS, '_docx_img')

CN_FONT = '微软雅黑'
CN_SERIF = '等线'
CODE_FONT = 'Consolas'


def set_run_font(run, name=CN_FONT, size=None, bold=None, color=None):
    run.font.name = name
    run._element.rPr.rFonts.set(qn('w:eastAsia'), name)
    if size is not None:
        run.font.size = Pt(size)
    if bold is not None:
        run.bold = bold
    if color is not None:
        run.font.color.rgb = color


def add_inline(par, text, size=10.5, base_color=None):
    """处理 **粗体** 与 `代码` 两种行内标记。"""
    tokens = re.split(r'(\*\*.+?\*\*|`.+?`)', text)
    for tok in tokens:
        if not tok:
            continue
        if tok.startswith('**') and tok.endswith('**') and len(tok) > 4:
            r = par.add_run(tok[2:-2])
            set_run_font(r, CN_FONT, size, bold=True, color=base_color)
        elif tok.startswith('`') and tok.endswith('`') and len(tok) > 2:
            r = par.add_run(tok[1:-1])
            set_run_font(r, CODE_FONT, size - 0.5, color=RGBColor(0x8B, 0x3A, 0x1F))
            r._element.rPr.rFonts.set(qn('w:eastAsia'), CN_FONT)
        else:
            r = par.add_run(tok)
            set_run_font(r, CN_FONT, size, color=base_color)


def prepare_image(path, max_w=1600):
    """压缩一份 JPEG 副本嵌入文档, 避免 docx 体积过大。"""
    os.makedirs(IMG_TMP, exist_ok=True)
    base = os.path.splitext(os.path.basename(path))[0]
    out = os.path.join(IMG_TMP, base + '.jpg')
    with Image.open(path) as im:
        im = im.convert('RGB')
        w, h = im.size
        if w > max_w:
            im = im.resize((max_w, int(h * max_w / w)), Image.LANCZOS)
        im.save(out, 'JPEG', quality=92, optimize=True)
    return out


def main():
    if not os.path.exists(MD):
        print('缺少', MD)
        return 1

    with open(MD, encoding='utf-8') as f:
        lines = f.read().splitlines()

    doc = docx.Document()

    # ---- 页面 ----
    sec = doc.sections[0]
    sec.page_width, sec.page_height = Cm(21.0), Cm(29.7)
    sec.top_margin = sec.bottom_margin = Cm(2.2)
    sec.left_margin = sec.right_margin = Cm(2.2)

    # ---- 正文默认样式 ----
    normal = doc.styles['Normal']
    normal.font.name = CN_FONT
    normal.font.size = Pt(10.5)
    normal.element.rPr.rFonts.set(qn('w:eastAsia'), CN_FONT)
    normal.paragraph_format.line_spacing = 1.45
    normal.paragraph_format.space_after = Pt(6)

    for lvl, size in ((1, 15), (2, 13), (3, 11.5)):
        st = doc.styles['Heading %d' % lvl]
        st.font.name = CN_FONT
        st.element.rPr.rFonts.set(qn('w:eastAsia'), CN_FONT)
        st.font.size = Pt(size)
        st.font.bold = True
        st.font.color.rgb = RGBColor(0x1F, 0x1A, 0x0A)
        st.paragraph_format.space_before = Pt(12 if lvl == 1 else 9)
        st.paragraph_format.space_after = Pt(5)

    i = 0
    n = len(lines)
    figure_no = 0
    while i < n:
        raw = lines[i]
        line = raw.rstrip()
        stripped = line.strip()

        if not stripped or stripped == '---':
            i += 1
            continue

        # ---------- 图片 ----------
        m = re.match(r'!\[(.*?)\]\((.*?)\)', stripped)
        if m:
            alt, rel = m.group(1), m.group(2)
            src = os.path.join(DOCS, rel)
            if os.path.exists(src):
                figure_no += 1
                pic_par = doc.add_paragraph()
                pic_par.alignment = WD_ALIGN_PARAGRAPH.CENTER
                pic_par.paragraph_format.space_before = Pt(8)
                pic_par.paragraph_format.space_after = Pt(2)
                pic_par.add_run().add_picture(prepare_image(src), width=Cm(16.0))
                cap = doc.add_paragraph()
                cap.alignment = WD_ALIGN_PARAGRAPH.CENTER
                cap.paragraph_format.space_after = Pt(10)
                cr = cap.add_run('图 %d  %s' % (figure_no, alt))
                set_run_font(cr, CN_SERIF, 9, color=RGBColor(0x55, 0x55, 0x55))
            i += 1
            continue

        # ---------- 标题 ----------
        if stripped.startswith('### '):
            doc.add_heading(stripped[4:], level=3)
            i += 1
            continue
        if stripped.startswith('## '):
            doc.add_heading(stripped[3:], level=2)
            i += 1
            continue
        if stripped.startswith('# '):
            doc.add_heading(stripped[2:], level=1)
            i += 1
            continue

        # ---------- 表格 ----------
        if stripped.startswith('|'):
            rows = []
            while i < n and lines[i].strip().startswith('|'):
                cells = [c.strip() for c in lines[i].strip().strip('|').split('|')]
                if not all(re.fullmatch(r':?-{2,}:?', c) for c in cells if c):
                    rows.append(cells)
                i += 1
            if rows:
                cols = max(len(r) for r in rows)
                table = doc.add_table(rows=0, cols=cols)
                table.style = 'Table Grid'
                table.alignment = WD_TABLE_ALIGNMENT.CENTER
                for ri, row in enumerate(rows):
                    cells = table.add_row().cells
                    for ci in range(cols):
                        txt = row[ci] if ci < len(row) else ''
                        par = cells[ci].paragraphs[0]
                        par.paragraph_format.space_after = Pt(2)
                        par.paragraph_format.line_spacing = 1.15
                        add_inline(par, txt, size=9.5)
                        if ri == 0:
                            for r in par.runs:
                                r.bold = True
                doc.add_paragraph().paragraph_format.space_after = Pt(2)
            continue

        # ---------- 列表 ----------
        if stripped.startswith('- '):
            par = doc.add_paragraph(style='List Bullet')
            par.paragraph_format.space_after = Pt(3)
            par.paragraph_format.line_spacing = 1.35
            add_inline(par, stripped[2:])
            i += 1
            continue

        # ---------- 代码块 ----------
        if stripped.startswith('```'):
            i += 1
            buf = []
            while i < n and not lines[i].strip().startswith('```'):
                buf.append(lines[i])
                i += 1
            i += 1
            for code_line in buf:
                par = doc.add_paragraph()
                par.paragraph_format.space_after = Pt(0)
                par.paragraph_format.line_spacing = 1.1
                par.paragraph_format.left_indent = Cm(0.6)
                r = par.add_run(code_line if code_line else ' ')
                set_run_font(r, CODE_FONT, 9, color=RGBColor(0x33, 0x33, 0x33))
                r._element.rPr.rFonts.set(qn('w:eastAsia'), CN_FONT)
            doc.add_paragraph().paragraph_format.space_after = Pt(2)
            continue

        # ---------- 普通段落 ----------
        par = doc.add_paragraph()
        par.paragraph_format.first_line_indent = Cm(0.0)
        add_inline(par, stripped)
        i += 1

    doc.save(OUT)
    size_mb = os.path.getsize(OUT) / 1024 / 1024
    print('已生成 %s (%.1f MB, 图片 %d 张)' % (OUT, size_mb, figure_no))
    return 0


if __name__ == '__main__':
    sys.exit(main())