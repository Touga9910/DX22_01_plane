"""Doxygenが生成したHTMLの文字別索引だけを補正する。"""
from __future__ import annotations

import sys

sys.dont_write_bytecode = True

import argparse
from collections import Counter, OrderedDict
from html import unescape
from html.parser import HTMLParser
import json
from pathlib import Path
import re
from urllib.parse import unquote, urlsplit


class IndexRepairError(ValueError):
    """生成物の形式や索引の不整合を安全に補正できない場合の例外。"""


class _IndexParser(HTMLParser):
    def __init__(self, text: str) -> None:
        super().__init__(convert_charrefs=True)
        self.anchors: set[str] = set()
        self.quick_links: list[str] = []
        self.quick_link_spans: list[tuple[str, int, int]] = []
        self.ids: Counter[str] = Counter()
        self.target_owners: dict[str, set[int]] = {}
        self.is_doxygen = False
        self._element = 0
        self._line_offsets = [0] + [match.end() for match in re.finditer("\n", text)]
        self.feed(text)
        self.close()

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        values = dict(attrs)
        self._element += 1
        if tag == "meta" and (values.get("name") or "").lower() == "generator":
            self.is_doxygen = bool(re.match(r"Doxygen(?:\s|$)", values.get("content") or "", re.I))
        identifier = values.get("id")
        if identifier:
            self.ids[identifier] += 1
        targets = {identifier} if identifier else set()
        if tag == "a" and values.get("name"):
            targets.add(values["name"])
        for target in targets:
            self.anchors.add(target)
            self.target_owners.setdefault(target, set()).add(self._element)
        if tag == "a" and "qindex" in (values.get("class") or "").split():
            href = values.get("href") or ""
            self.quick_links.append(href)
            # 属性全体を順に読むことで、別属性の文字列内にあるhrefは対象にしない。
            raw = self.get_starttag_text()
            tag_name = re.match(r"<\s*[^\s/>]+", raw)
            attributes = list(re.finditer(
                r'''(?P<name>[^\s=/>]+)(?:\s*=\s*(?:"(?P<double>[^"]*)"|'(?P<single>[^']*)'|(?P<bare>[^\s>]+)))?''',
                raw[tag_name.end():] if tag_name else "",
            ))
            matches = [match for match in attributes if match["name"].lower() == "href"]
            if len(matches) != 1:
                raise IndexRepairError("文字別リンクのhref属性を一意に取得できません")
            match = matches[0]
            group = next((name for name in ("double", "single", "bare") if match[name] is not None), None)
            if group is None or unescape(match[group]) != href:
                raise IndexRepairError("文字別リンクのhref属性が未対応の形式です")
            line, column = self.getpos()
            offset = self._line_offsets[line - 1] + column + tag_name.end()
            self.quick_link_spans.append((href, offset + match.start(group), offset + match.end(group)))

    def require_unique_targets(self) -> None:
        duplicates = sorted(target for target, owners in self.target_owners.items() if len(owners) > 1)
        if duplicates:
            raise IndexRepairError(f"索引ページ内のIDまたは名前付きアンカーが重複しています: {duplicates}")


def _content_bounds(text: str) -> tuple[int, int]:
    try:
        start = text.index('<div class="contents">')
        end = text.index('</div><!-- contents -->', start)
    except ValueError as error:
        raise IndexRepairError("未対応の索引HTMLです: contents領域が見つかりません") from error
    return start, end


def _member_items(text: str) -> list[str]:
    start, end = _content_bounds(text)
    return re.findall(r"<li>.*?</li>", text[start:end], re.S)


def _self_targets(parser: _IndexParser, filename: str) -> set[str]:
    result = set()
    for href in parser.quick_links:
        link = urlsplit(href)
        if not link.scheme and not link.netloc and unquote(link.path) in ("", filename) and link.fragment:
            result.add(unquote(link.fragment))
    return result


def _local_target(href: str, source: Path, directory: Path) -> tuple[Path, str]:
    """文字別リンクを生成ディレクトリ直下のHTMLと復号済みfragmentへ解決する。"""
    try:
        link = urlsplit(href)
        if link.scheme or link.netloc or link.query:
            raise IndexRepairError(f"未対応の文字別リンクです: {source.name}: {href}")
        candidate = directory / unquote(link.path) if link.path else source
        target = candidate.resolve()
        if candidate.is_symlink() or target.parent != directory or target.suffix.lower() != ".html":
            raise IndexRepairError(f"生成ディレクトリ外への文字別リンクです: {source.name}: {href}")
    except (OSError, ValueError) as error:
        if isinstance(error, IndexRepairError):
            raise
        raise IndexRepairError(f"文字別リンク先を解決できません: {source.name}: {href}") from error
    return target, unquote(link.fragment)


def _repair_encoded_letter_links(text: str, source: Path, directory: Path, get_parser) -> tuple[str, dict[str, int]]:
    """記号が符号化された既存アンカーへの同一・別ページのqindexリンクを補正する。"""
    parser = _IndexParser(text)
    replacements = []
    corrected = {"destructor_links_corrected": 0, "underscore_links_corrected": 0}
    aliases = {"index_~": ("index__7E", "destructor_links_corrected"),
               "index__": ("index__5F", "underscore_links_corrected")}
    for href, start, end in parser.quick_link_spans:
        target, fragment = _local_target(href, source, directory)
        if fragment not in aliases:
            continue
        replacement, metric = aliases[fragment]
        anchors = get_parser(target).anchors
        if fragment in anchors or replacement not in anchors:
            continue
        raw = text[start:end]
        prefix, separator, raw_fragment = raw.rpartition("#")
        if not separator or unquote(unescape(raw_fragment)) != fragment:
            raise IndexRepairError(f"未対応の文字別fragment表記です: {source.name}: {href}")
        replacements.append((start, end, prefix + "#" + replacement))
        corrected[metric] += 1
    for start, end, value in reversed(replacements):
        text = text[:start] + value + text[end:]
    return text, corrected


def _repair_text(text: str, filename: str) -> tuple[str, dict]:
    """1ページの補正をメモリー内で行い、元のメンバー項目を維持する。"""
    original_items = _member_items(text)
    parser = _IndexParser(text)
    parser.require_unique_targets()
    missing = _self_targets(parser, filename) - parser.anchors
    added: list[str] = []
    if missing:
        if not all(re.fullmatch(r"index_[a-z]", anchor) for anchor in missing):
            raise IndexRepairError(f"未対応の文字別アンカーです: {sorted(missing)}")
        start, end = _content_bounds(text)
        content = text[start:end]
        lists = list(re.finditer(r"<ul>\s*(?P<items>(?:<li>.*?</li>\s*)+)</ul>", content, re.S))
        if len(lists) != 1:
            raise IndexRepairError("文字見出しを追加する対象が、単一の平坦なメンバー一覧ではありません")
        listing = lists[0]
        items = re.findall(r"<li>.*?</li>", listing["items"], re.S)
        groups: OrderedDict[str, list[str]] = OrderedDict()
        previous = ""
        for item in items:
            if re.search(r"<(?:ul|ol)\b", item, re.I) or len(re.findall(r"<li\b", item, re.I)) != 1:
                raise IndexRepairError("入れ子のメンバー一覧は補正できません")
            plain = unescape(re.sub(r"<[^>]+>", "", item)).lstrip()
            letter = plain[:1].lower()
            if not re.fullmatch(r"[a-z]", letter):
                raise IndexRepairError(f"未対応のメンバー先頭文字です: {plain!r}")
            if previous and letter < previous:
                raise IndexRepairError("メンバー一覧が先頭文字の昇順ではありません")
            previous = letter
            groups.setdefault(letter, []).append(item)
        expected = {"index_" + letter for letter in groups}
        if expected != missing:
            raise IndexRepairError("既存アンカーと重複する、または一部だけが欠けた文字見出しは補正できません")
        newline_match = re.search(r"\r\n|\n|\r", text)
        newline = newline_match.group(0) if newline_match else "\n"
        sections = []
        for letter, members in groups.items():
            anchor = "index_" + letter
            sections.append(
                f'<h3 class="doxsection"><a id="{anchor}" name="{anchor}"></a>- {letter} -</h3><ul>'
                + newline + newline.join(members) + newline + "</ul>"
            )
            added.append(anchor)
        replacement = (newline * 3).join(sections)
        left, right = start + listing.start(), start + listing.end()
        text = text[:left] + replacement + text[right:]

    parser = _IndexParser(text)
    parser.require_unique_targets()
    if _self_targets(parser, filename) - parser.anchors:
        raise IndexRepairError("補正後も文字別索引のリンク先が不足しています")
    if _member_items(text) != original_items:
        raise IndexRepairError("補正によってメンバー項目の内容または順序が変わりました")
    return text, {
        "destructor_links_corrected": 0,
        "underscore_links_corrected": 0,
        "letter_anchors_added": added,
        "member_count": len(original_items),
    }


def repair_indexes(html_dir: Path) -> dict:
    """メンバーとファイル直下APIの索引を検証してから補正し、実施内容を返す。

    index.htmlと各候補のDoxygen生成情報を確認する。全候補の内容、項目順、
    アンカーと文字別リンクを検証できるまでは、生成ファイルへ書き込まない。
    対応できない形式や不整合ではIndexRepairErrorを送出する。
    """
    directory = Path(html_dir).expanduser().resolve()
    index = directory / "index.html"
    if not directory.is_dir() or not index.is_file():
        raise IndexRepairError(f"index.htmlのある生成HTMLディレクトリを指定してください: {directory}")

    originals: dict[Path, bytes] = {}
    parsed: dict[Path, _IndexParser] = {}

    def read_generated(path: Path) -> str:
        if path.is_symlink() or path.resolve().parent != directory:
            raise IndexRepairError(f"生成ディレクトリ外を参照するHTMLは補正できません: {path}")
        try:
            data = path.read_bytes()
            text = data.decode("utf-8")
        except (OSError, UnicodeError) as error:
            raise IndexRepairError(f"UTF-8の生成HTMLを読み取れません: {path.name}") from error
        parser = _IndexParser(text)
        if not parser.is_doxygen:
            raise IndexRepairError(f"Doxygenの生成HTMLではありません: {path.name}")
        parser.require_unique_targets()
        originals[path] = data
        parsed[path] = parser
        return text

    read_generated(index)
    candidates = sorted({
        path
        for pattern in ("functions*.html", "globals*.html")
        for path in directory.glob(pattern)
        if path.is_file()
    })
    texts = {path: read_generated(path) for path in candidates}

    def get_parser(path: Path) -> _IndexParser:
        if path not in parsed:
            read_generated(path)
        return parsed[path]

    plan: list[tuple[Path, bytes]] = []
    entries = []
    for path in candidates:
        before, corrected = _repair_encoded_letter_links(texts[path], path, directory, get_parser)
        after, edits = _repair_text(before, path.name)
        if _member_items(after) != _member_items(texts[path]):
            raise IndexRepairError("補正によってメンバー項目の内容または順序が変わりました")
        edits.update(corrected)
        after_bytes = after.encode("utf-8")
        parsed[path] = _IndexParser(after)
        changed = originals[path] != after_bytes
        entries.append({"file": path.name, "changed": changed, **edits})
        if changed:
            plan.append((path, after_bytes))

    # 別ページへ移動する文字別リンクも、補正予定の内容に対して検証する。
    for path in candidates:
        for href in parsed[path].quick_links:
            target, fragment = _local_target(href, path, directory)
            if fragment and fragment not in get_parser(target).anchors:
                raise IndexRepairError(f"未対応の文字別リンク先がありません: {path.name}: {href}")

    # 検証中の再生成も検出し、全ファイルの照合が済んでから書き込みへ進む。
    for path, before in originals.items():
        if path.read_bytes() != before:
            raise IndexRepairError(f"検証中に生成HTMLが変更されました: {path.name}")
    for path, after in plan:
        path.write_bytes(after)
    changed_files = [path.name for path, _ in plan]
    return {
        "ok": True,
        "scope": "generated HTML indexes only",
        "html_dir": str(directory),
        "candidate_file_count": len(candidates),
        "files": entries,
        "changed_files": changed_files,
        "changed_file_count": len(changed_files),
    }


def main(argv: list[str] | None = None) -> int:
    """単独CLIから補正を実行し、JSONの結果を出力する。"""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("html_dir", type=Path, help="index.htmlを含むDoxygen生成HTMLディレクトリ")
    parser.add_argument("--report", type=Path, help="補正結果を保存する新規JSONのパス")
    args = parser.parse_args(argv)
    try:
        report = repair_indexes(args.html_dir)
        if args.report:
            args.report.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    except (IndexRepairError, OSError) as error:
        parser.exit(1, f"索引補正に失敗しました: {error}\n")
    print(json.dumps(report, ensure_ascii=True, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
