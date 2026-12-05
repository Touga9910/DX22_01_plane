"""生成済みDoxygen HTMLの参照先と文字コードを、書き換えずに検証する。"""
from __future__ import annotations

import argparse
from collections import Counter
from html.parser import HTMLParser
import json
from pathlib import Path
import re
import sys
from urllib.parse import unquote, urljoin, urlsplit
from urllib.request import url2pathname


_VOID = {"area", "base", "br", "col", "embed", "hr", "img", "input", "link",
         "meta", "param", "source", "track", "wbr"}
_DOC_TAG = re.compile(
    r"(?<![A-Za-z0-9_])[@\\](?:brief|details|param|tparam|return|returns|retval|"
    r"note|pre|post|see|warning)\b|</?summary\b"
)


class _Node:
    def __init__(self, tag: str = "", attrs=(), parent=None, line: int = 1):
        self.tag, self.attrs, self.parent, self.line = tag, dict(attrs), parent, line
        self.children: list[_Node | str] = []

    def classes(self) -> list[str]:
        return self.attrs.get("class", "").split()

    def text(self) -> str:
        if self.tag in {"script", "style"}:
            return ""
        return "".join(c.text() if isinstance(c, _Node) else c for c in self.children)


class _Page(HTMLParser):
    def __init__(self, text: str):
        super().__init__(convert_charrefs=True)
        self.root = _Node()
        self.stack = [self.root]
        self.nodes: list[_Node] = []
        self.anchors: dict[str, _Node] = {}
        self.ids: Counter[str] = Counter()
        self.references: list[tuple[int, str, str]] = []
        self.styles: list[tuple[int, str]] = []
        self.visible: list[tuple[int, str]] = []
        self.base_href: str | None = None
        self.feed(text)

    def handle_starttag(self, tag, attrs):
        node = _Node(tag, attrs, self.stack[-1], self.getpos()[0])
        node.parent.children.append(node)
        self.nodes.append(node)
        if "id" in node.attrs:
            self.ids[node.attrs["id"]] += 1
            self.anchors[node.attrs["id"]] = node
        if tag == "a" and "name" in node.attrs:
            self.anchors.setdefault(node.attrs["name"], node)
        if tag == "base":
            if self.base_href is None:
                self.base_href = node.attrs.get("href")
        else:
            for attr in ("href", "src", "data", "poster"):
                if node.attrs.get(attr):
                    role = f"{tag}.{attr}"
                    if tag == "link" and "stylesheet" in node.attrs.get("rel", "").split():
                        role = "stylesheet"
                    self.references.append((node.line, role, node.attrs[attr]))
        if node.attrs.get("style"):
            self.styles.append((node.line, node.attrs["style"]))
        if tag not in _VOID:
            self.stack.append(node)

    def handle_startendtag(self, tag, attrs):
        depth = len(self.stack)
        self.handle_starttag(tag, attrs)
        if len(self.stack) > depth:
            self.stack.pop()

    def handle_endtag(self, tag):
        for i in range(len(self.stack) - 1, 0, -1):
            if self.stack[i].tag == tag:
                del self.stack[i:]
                break

    def handle_data(self, data):
        self.stack[-1].children.append(data)
        tags = {n.tag for n in self.stack}
        if "style" in tags:
            self.styles.append((self.getpos()[0], data))
        if not tags.intersection({"script", "style", "pre", "code", "tt"}) and not any(
            {"fragment", "tt"}.intersection(n.classes()) for n in self.stack
        ):
            self.visible.append((self.getpos()[0], data))


def _walk(node):
    for child in node.children:
        if isinstance(child, _Node):
            yield child
            yield from _walk(child)


def _quoted(text: str, start: int) -> tuple[str, int]:
    """引用符内を取り出す。エスケープは呼び出し側で解釈する。"""
    quote, i = text[start], start + 1
    while i < len(text):
        if text[i] == "\\":
            i += 2
        elif text[i] == quote:
            return text[start + 1:i], i + 1
        else:
            i += 1
    return text[start + 1:], len(text)


def _css_unescape(value: str) -> str:
    def replace(match):
        token = match.group(1)
        if re.fullmatch(r"[0-9A-Fa-f]{1,6}\s?", token):
            number = int(token.strip(), 16)
            return chr(number) if 0 < number <= 0x10FFFF else "\ufffd"
        return "" if token in {"\r", "\n", "\r\n", "\f"} else token
    return re.sub(r"\\([0-9A-Fa-f]{1,6}\s?|\r\n|[\s\S])", replace, value)


def _css_references(text: str):
    # コメントの改行数を残し、診断の行番号を元のCSSに合わせる。
    clean = re.sub(r"/\*.*?\*/", lambda m: "\n" * m[0].count("\n"), text, flags=re.S)
    for match in re.finditer(r"\burl\(\s*|@import\s+", clean, re.I):
        i = match.end()
        quoted = i < len(clean) and clean[i] in "\"'"
        if quoted:
            value, _ = _quoted(clean, i)
        elif match[0].lower().startswith("@import"):
            continue  # url(...)形式は次のurl一致で扱う。
        else:
            end = i
            while end < len(clean) and clean[end] != ")":
                end += 2 if clean[end] == "\\" else 1
            value = clean[i:end].strip()
        imported_url = re.search(r"@import\s*$", clean[:match.start()], re.I)
        kind = "css_import" if match[0].lower().startswith("@import") or imported_url else "css_url"
        yield clean.count("\n", 0, match.start()) + 1, kind, _css_unescape(value)


def _js_unescape(value: str) -> str:
    replacements = {"n": "\n", "r": "\r", "t": "\t", "b": "\b", "f": "\f", "v": "\v", "0": "\0"}
    def replace(match):
        token = match.group(1)
        if token.startswith(("u", "x")) and len(token) > 1:
            try:
                return chr(int(token[1:], 16))
            except ValueError:
                pass
        return "" if token in {"\n", "\r", "\r\n"} else replacements.get(token, token)
    return re.sub(r"\\(u[0-9A-Fa-f]{4}|x[0-9A-Fa-f]{2}|\r\n|[\s\S])", replace, value)


def _js_tokens(text: str):
    """コメントや文字列中の見かけのimportを参照として扱わない。"""
    tokens, i = [], 0
    while i < len(text):
        ch = text[i]
        if ch.isspace():
            i += 1
        elif text.startswith("//", i):
            end = text.find("\n", i + 2)
            i = len(text) if end < 0 else end
        elif text.startswith("/*", i):
            end = text.find("*/", i + 2)
            i = len(text) if end < 0 else end + 2
        elif ch == "/" and (not tokens or tokens[-1][1] in {
            "=", "(", "[", "{", ",", ":", ";", "!", "?", "return", "throw", "case", "=>"
        }):
            # 一般的な正規表現リテラル内のimportらしい文字列も除外する。
            i += 1
            in_class = False
            while i < len(text):
                if text[i] == "\\":
                    i += 2
                    continue
                if text[i] == "[":
                    in_class = True
                elif text[i] == "]":
                    in_class = False
                elif text[i] == "/" and not in_class:
                    i += 1
                    break
                i += 1
            tokens.append(("regex", "", 0))
        elif ch in "\"'`":
            value, end = _quoted(text, i)
            tokens.append(("template" if ch == "`" else "string", _js_unescape(value), text.count("\n", 0, i) + 1))
            i = end
        elif ch.isalpha() or ch in "_$":
            end = i + 1
            while end < len(text) and (text[end].isalnum() or text[end] in "_$"):
                end += 1
            tokens.append(("word", text[i:end], text.count("\n", 0, i) + 1))
            i = end
        else:
            tokens.append(("punct", ch, text.count("\n", 0, i) + 1))
            i += 1
    return tokens


def _js_imports(text: str):
    tokens = _js_tokens(text)
    for i, (kind, value, line) in enumerate(tokens):
        if kind != "word" or value not in {"import", "export"} or (i and tokens[i - 1][1] == "."):
            continue
        following = tokens[i + 1:i + 101]
        if not following:
            continue
        if value == "import" and following[0][0] == "string":
            yield line, following[0][1]
        elif value == "import" and len(following) > 1 and following[0][1] == "(" and following[1][0] == "string":
            yield line, following[1][1]
        else:
            for j, token in enumerate(following[:-1]):
                if token[1] == ";":
                    break
                if token[1] == "from" and following[j + 1][0] == "string":
                    yield line, following[j + 1][1]
                    break


class _Verifier:
    def __init__(self, root: Path):
        self.root = root.resolve()
        self.errors: list[dict] = []
        self.counts = Counter({key: 0 for key in (
            "html_files", "css_files", "javascript_files", "local_references",
            "external_references", "fragment_references", "quick_index_checks",
            "bare_module_imports_skipped", "duplicate_ids"
        )})
        self.pages: dict[Path, _Page] = {}
        self.pending: list[tuple[Path, str]] = []
        self.checked: set[tuple[Path, str]] = set()
        self._error_keys: set[tuple] = set()

    def error(self, code: str, path: Path, line: int, message: str, **details):
        try:
            file = path.relative_to(self.root).as_posix()
        except ValueError:
            file = str(path)
        key = (code, file, line, message, details.get("reference"))
        if key not in self._error_keys:
            self._error_keys.add(key)
            self.errors.append({"code": code, "file": file, "line": line, "message": message, **details})

    def read(self, path: Path) -> str | None:
        try:
            text = path.read_bytes().decode("utf-8-sig", errors="strict")
        except UnicodeDecodeError as exc:
            self.error("invalid_utf8", path, 1, "UTF-8として読み込めません。", byte_offset=exc.start)
            return None
        except OSError as exc:
            self.error("read_error", path, 1, "ファイルを読み込めません。", detail=str(exc))
            return None
        if "\ufffd" in text:
            self.error("replacement_character", path, text.count("\n", 0, text.index("\ufffd")) + 1, "置換文字U+FFFDが含まれています。")
        return text

    def reference(self, source: Path, line: int, role: str, value: str):
        if not value:
            return
        try:
            raw = value.replace("\\", "/")
            parts = urlsplit(raw)
            # //host/... は外部URL、明示的なWindows UNCやfile://host/... はルート外参照として扱う。
            if parts.netloc and not parts.scheme and not value.startswith("\\\\"):
                self.counts["external_references"] += 1
                return
            base = source.as_uri()
            if source in self.pages and self.pages[source].base_href:
                base = urljoin(base, self.pages[source].base_href)
            drive_path = bool(re.match(r"^[A-Za-z]:/", raw))
            joined = parts if drive_path else urlsplit(urljoin(base, raw))
        except ValueError:
            self.error("invalid_url", source, line, "参照URLを解釈できません。", reference=value)
            return
        if joined.scheme != "file" and not drive_path:
            self.counts["external_references"] += 1
            return
        self.counts["local_references"] += 1
        if joined.netloc and joined.netloc.lower() != "localhost":
            self.error("outside_html_root", source, line, "HTMLルート外のファイル参照です。", reference=value)
            return
        if drive_path:
            target = Path(unquote(raw))
        elif parts.path.startswith("/") and not parts.scheme and not parts.netloc:
            target = self.root / unquote(parts.path).lstrip("/")
        else:
            target = Path(url2pathname(joined.path))
        try:
            target = target.resolve()
            if not target.is_relative_to(self.root):
                self.error("outside_html_root", source, line, "参照先がHTMLルートの外です。", reference=value, target=str(target))
                return
            if target.is_dir():
                target = target / "index.html"
            if not target.is_file():
                self.error("missing_local_file", source, line, "ローカル参照先がありません。", reference=value, target=str(target))
                return
        except (OSError, ValueError, UnicodeError) as exc:
            self.error("invalid_url", source, line, "参照先のパスを解釈できません。", reference=value, detail=str(exc))
            return
        suffix = target.suffix.lower()
        if suffix in {".html", ".htm"}:
            self.pending.append((target, "html"))
        elif suffix == ".css" or role in {"stylesheet", "css_import"}:
            self.pending.append((target, "css"))
        elif suffix in {".js", ".mjs"} or role in {"script.src", "js_import"}:
            self.pending.append((target, "js"))
        if joined.fragment and suffix in {".html", ".htm", ".svg"}:
            self.counts["fragment_references"] += 1
            page = self.load_page(target, count_html=suffix != ".svg")
            if page is not None and unquote(joined.fragment) not in page.anchors:
                self.error("missing_fragment", source, line, "参照先のアンカーがありません。", reference=value, target=str(target))

    def load_page(self, path: Path, *, count_html=True) -> _Page | None:
        if path in self.pages:
            return self.pages[path]
        text = self.read(path)
        if text is None:
            return None
        page = _Page(text)
        self.pages[path] = page
        if count_html:
            self.counts["html_files"] += 1
        for key, count in page.ids.items():
            if count > 1:
                self.counts["duplicate_ids"] += 1
                self.error("duplicate_id", path, page.anchors[key].line, "同じidが複数の要素にあります。", id=key, occurrences=count)
        if count_html:
            for line, data in page.visible:
                for match in _DOC_TAG.finditer(data):
                    self.error("uninterpreted_doxygen_tag", path, line + data.count("\n", 0, match.start()), "未解釈の文書タグが表示されています。", tag=match[0])
            for node in page.nodes:
                if node.tag == "summary" and (node.parent is None or node.parent.tag != "details"):
                    self.error("uninterpreted_doxygen_tag", path, node.line, "文書のsummaryタグがHTMLへ残っています。", tag="summary")
        return page

    def quick_indexes(self, path: Path, page: _Page):
        for link in page.nodes:
            href, label = link.attrs.get("href", ""), link.text().strip().casefold()
            if link.tag != "a" or "qindex" not in link.classes() or len(label) != 1:
                continue
            # 別ページの文字見出しにも、通常の参照検査と同じ基準で辿る。
            try:
                raw = href.replace("\\", "/")
                parts = urlsplit(raw)
                base = urljoin(path.as_uri(), page.base_href) if page.base_href else path.as_uri()
                joined = urlsplit(urljoin(base, raw))
                fragment = unquote(joined.fragment)
                if joined.scheme != "file" or joined.netloc not in ("", "localhost") or not fragment.startswith("index_"):
                    continue
                if parts.path.startswith("/") and not parts.scheme and not parts.netloc:
                    target = self.root / unquote(parts.path).lstrip("/")
                else:
                    target = Path(url2pathname(joined.path))
                target = target.resolve()
                if not target.is_relative_to(self.root) or not target.is_file() or target.suffix.lower() not in {".html", ".htm"}:
                    continue  # ルート外・欠落等は通常の参照検査で報告する。
            except (OSError, ValueError, UnicodeError):
                continue
            self.counts["quick_index_checks"] += 1
            destination = self.load_page(target)
            anchor = destination.anchors.get(fragment) if destination is not None else None
            if anchor is None:
                continue  # 参照検査でmissing_fragmentとして報告する。
            heading = anchor
            while heading is not None and heading.tag not in {"h1", "h2", "h3", "h4", "h5", "h6"}:
                heading = heading.parent
            listing = None
            if heading is not None and heading.parent is not None:
                siblings = heading.parent.children
                listing = next((n for n in siblings[siblings.index(heading) + 1:] if isinstance(n, _Node)), None)
            first = next((n for n in listing.children if isinstance(n, _Node) and n.tag == "li"), None) if listing is not None and listing.tag == "ul" else None
            content = anchor
            while content is not None and "contents" not in content.classes():
                content = content.parent
            expected = next((n for n in _walk(content) if n.tag == "li" and n.text().lstrip().casefold().startswith(label)), None) if content is not None else None
            if first is None or first is not expected:
                self.error("quick_index_first_member", path, link.line, "文字別リンクが、その文字の最初のメンバー一覧へ着地しません。", reference=href, letter=label)

    def run(self) -> dict:
        if not self.root.is_dir():
            self.error("root_not_directory", self.root, 1, "HTMLルートがディレクトリではありません。")
        else:
            self.pending.extend((p, "html") for p in sorted(self.root.rglob("*")) if p.is_file() and p.suffix.lower() in {".html", ".htm"})
            if not self.pending:
                self.error("no_html_files", self.root, 1, "HTMLファイルがありません。")
            while self.pending:
                path, kind = self.pending.pop()
                path = path.resolve()
                if not path.is_relative_to(self.root):
                    self.error("outside_html_root", path, 1, "検査対象がHTMLルートの外です。")
                    continue
                if (path, kind) in self.checked:
                    continue
                self.checked.add((path, kind))
                if kind == "html":
                    page = self.load_page(path)
                    if page is None:
                        continue
                    for line, role, value in page.references:
                        self.reference(path, line, role, value)
                    for line, style in page.styles:
                        for offset, role, value in _css_references(style):
                            self.reference(path, line + offset - 1, role, value)
                    self.quick_indexes(path, page)
                else:
                    text = self.read(path)
                    if text is None:
                        continue
                    self.counts["css_files" if kind == "css" else "javascript_files"] += 1
                    if kind == "css":
                        for line, role, value in _css_references(text):
                            self.reference(path, line, role, value)
                    else:
                        for line, value in _js_imports(text):
                            if not value.startswith((".", "/")) and not re.match(r"[A-Za-z][A-Za-z0-9+.-]*:", value):
                                self.counts["bare_module_imports_skipped"] += 1
                                continue
                            self.reference(path, line, "js_import", value)
        self.errors.sort(key=lambda x: (x["file"], x["line"], x["code"], x.get("reference", "")))
        self.counts["errors"] = len(self.errors)
        return {"ok": not self.errors, "html_dir": str(self.root), "counts": dict(self.counts),
                "errors": self.errors,
                "limits": ["任意のJavaScriptは実行せず、文字列リテラルを使うimport参照だけを追跡する。",
                           "import mapを必要とする裸のモジュール名は対象外。JSデータ配列の文字列はリンクとみなさない。"]}


def verify_html(html_dir: Path) -> dict:
    """HTMLと実参照のCSS/JSを検査し、件数と構造化エラーを返す。ファイルは変更しない。"""
    return _Verifier(Path(html_dir)).run()


def main() -> int:
    """単独実行時はJSONを表示し、失敗があれば終了コード1を返す。"""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("html_dir", type=Path)
    parser.add_argument("--report", type=Path, help="検証JSONの保存先（省略時は標準出力のみ）")
    args = parser.parse_args()
    result = verify_html(args.html_dir)
    output = json.dumps(result, ensure_ascii=False, indent=2) + "\n"
    if args.report:
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(output, encoding="utf-8")
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    print(output, end="")
    return 0 if result["ok"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
