#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
"""Every Text and Label says how its words are read.

Names, titles and messages come from other people and are drawn letter by letter. So a Text or Label
whose text is not only words of ours has to set textFormat (Qt's default, AutoText, guesses it), as a
rule to Text.PlainText. The few that draw a bold name or a link (StyledText, RichText) build their
text from escaped parts (gui/include/chattext.h).

Qt's own controls (a Button, a MenuItem) draw their text the same way and have no textFormat: with
words that are not ours they need a contentItem of their own, as the app's controls have
(C.PillButton, C.MenuEntry).

    scripts/qmlcheck/plaintext.py [folder]     (without one: gui/src/qml)
    scripts/qmlcheck/plaintext.py --test       (what it finds and what it lets pass)

Words of ours are "...", qsTr("..."), these joined with + and a ? b : c of them. A Text without a
text needs textFormat too: its text comes from elsewhere. Exits with 1 and names the places.
"""
import re
import sys
from pathlib import Path

TOKEN = re.compile(r'''
	(?P<space>[ \t\r]+)
	| (?P<newline>\n)
	| (?P<comment>//[^\n]*|/\*.*?\*/)
	| (?P<string>"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*')
	| (?P<word>[A-Za-z_$][\w$]*)
	| (?P<number>\d[\w.]*)
	| (?P<sign>\?\?|\?\.(?!\d)|=>|&&|\|\||.)
''', re.VERBOSE | re.DOTALL)
# A / after one of these starts a regular expression, after anything else it divides
BEFORE_REGEX = set('(,=:[!&|?{};+') | {'&&', '||', '??', '=>', 'return', ''}
REGEX = re.compile(r'/(?:\\.|\[(?:\\.|[^\]\\\n])*\]|[^/\\\[\n])+/[a-z]*')
# Qt's controls that draw these properties themselves
CONTROLS = {name: ('text',) for name in ('Button', 'CheckBox', 'CheckDelegate', 'DelayButton', 'ItemDelegate', 'MenuBarItem', 'MenuItem',
	'RadioButton', 'RadioDelegate', 'RoundButton', 'SwipeDelegate', 'Switch', 'SwitchDelegate', 'TabButton', 'ToolButton')}
CONTROLS.update({'GroupBox': ('title',), 'TextField': ('placeholderText',), 'TextArea': ('placeholderText',)})
# Files whose controls show words of ours, although these come from a list
OWN_WORDS = {
	'EmojiPicker.qml',  # its own emoji
}
OPENING, CLOSING = set('({['), set(')}]')
# A line that goes on with the value of the line before
GOES_ON = set('?:+-*/%<>=&|,.([{') | {'??', '?.', '=>', '&&', '||'}


class Token:
	"""first: nothing stands before it on its line."""
	def __init__(self, kind, value, line, first):
		self.kind, self.value, self.line, self.first = kind, value, line, first


def template(code, at):
	"""The end of the `...` that starts at `at`, with what stands in its ${ }."""
	depth, i = 0, at + 1
	while i < len(code):
		if code[i] == '\\':
			i += 1
		elif depth == 0 and code[i] == '`':
			return i + 1
		elif depth == 0 and code.startswith('${', i):
			depth = 1
			i += 1
		elif depth and code[i] == '`':
			i = template(code, i) - 1
		elif depth and code[i] in '{}':
			depth += 1 if code[i] == '{' else -1
		i += 1
	return len(code)


def tokens(code):
	found, at, line, first = [], 0, 1, True
	while at < len(code):
		before = found[-1].value if found else ''
		regex = REGEX.match(code, at) if code[at] == '/' and before in BEFORE_REGEX and code[at + 1:at + 2] not in ('/', '*') else None
		if code[at] == '`':
			kind, value = 'template', code[at:template(code, at)]
		elif regex:
			kind, value = 'regex', regex.group()
		else:
			match = TOKEN.match(code, at)
			kind, value = match.lastgroup, match.group()
		at += len(value)
		if kind == 'newline':
			first = True
		elif kind not in ('space', 'comment'):
			found.append(Token(kind, value, line, first))
			first = False
		line += value.count('\n')
	return found


def pairs(found):
	"""Where each bracket closes."""
	ends, open_ones = {}, []
	for i, token in enumerate(found):
		if token.kind == 'sign' and token.value in OPENING:
			open_ones.append(i)
		elif token.kind == 'sign' and token.value in CLOSING and open_ones:
			ends[open_ones.pop()] = i
	return ends


def ours(value):
	"""Whether the value can only be words of ours."""
	ends = pairs(value)
	if not value:
		return False
	if ends.get(0) == len(value) - 1 and value[0].value == '(':
		return ours(value[1:-1])
	question, colon, waiting, plus, i = None, None, 0, None, 0
	while i < len(value):
		sign = value[i].value if value[i].kind == 'sign' else ''
		if i in ends:
			i = ends[i]
		elif sign == '?':
			if question is None:
				question = i
			else:
				waiting += 1
		elif sign == ':' and question is not None and colon is None:
			if waiting:
				waiting -= 1
			else:
				colon = i
		elif sign == '+' and plus is None:
			plus = i
		i += 1
	if question is not None:
		return colon is not None and ours(value[question + 1:colon]) and ours(value[colon + 1:])
	if plus is not None:
		return ours(value[:plus]) and ours(value[plus + 1:])
	if len(value) == 1:
		return value[0].kind in ('string', 'number')
	# Its other two are a note for translators and the number %n stands for
	return value[0].value == 'qsTr' and ends.get(1) == len(value) - 1 and value[2].kind == 'string' and value[3].value in (',', ')')


def bindings(found, ends, start, end):
	"""The object's own properties: name -> its value's tokens."""
	own, i = {}, start + 1
	name, value = None, 0
	while i < end:
		token = found[i]
		starts = (token.first or found[i - 1].value in (';', '{', '}')) and token.kind == 'word' \
			and (found[i - 1].value not in GOES_ON or i == start + 1)
		if starts or token.value == ';':
			if name:
				own[name] = found[value:i]
				name = None
			j = i
			while j + 2 < end and found[j + 1].value == '.':
				j += 2
			if starts and found[j + 1].value == ':':
				name, value = ''.join(t.value for t in found[i:j + 1]), j + 2
				i = j + 1
		elif i in ends:
			i = ends[i]
		i += 1
	if name:
		own[name] = found[value:end]
	return own


def check(code, drawn=frozenset(), own_words=False):
	"""
	(line, what is wrong) for each place. drawn: the app's own controls (C.) that draw their text themselves;
	own_words: the file is one of OWN_WORDS.
	"""
	found, bad = tokens(code), []
	ends = pairs(found)
	for i, token in enumerate(found):
		if token.kind != 'word' or i + 1 not in ends or found[i + 1].value != '{':
			continue
		own = bindings(found, ends, i + 1, ends[i + 1])
		if token.value in ('Text', 'Label'):
			how = own.get('textFormat')
			if (not how or how[-1].value == 'AutoText') and not ours(own.get('text', [])):
				bad.append((token.line, f'{token.value} without textFormat'))
		elif token.value in CONTROLS and 'contentItem' not in own and not own_words:
			if token.value in drawn and i > 1 and found[i - 2].value == 'C':
				continue
			if not all(ours(own[name]) for name in CONTROLS[token.value] if name in own):
				bad.append((token.line, f'{token.value} draws words that are not ours without a contentItem of its own'))
	return bad


def drawn_controls(folder):
	"""The app's own controls named as Qt's that have a contentItem of their own."""
	names = set()
	for name in CONTROLS:
		path = folder / 'controls' / f'{name}.qml'
		if path.is_file():
			found = tokens(path.read_text(encoding='utf-8'))
			ends = pairs(found)
			root = next((i for i, token in enumerate(found) if token.value == '{' and found[i - 1].value == name), None)
			if root in ends and 'contentItem' in bindings(found, ends, root, ends[root]):
				names.add(name)
	return names


def test():
	good = '''
		Text { text: "Hello" }
		Text { text: qsTr("%n player(s)", "", players.length) ; color: x.name }
		Text { textFormat: Text.PlainText; text: player.name }
		Label { text: on ? qsTr("On") : (other ? "a" : "b" + "c") }
		Text { // text: player.name
			text: qsTr("a // b { \\" }")
			color: name.replace(/["{]/g, "") ? "red" : `${name}{`
		}
		Item { property string text: player.name }
		TextField { text: player.name }
		Button { text: qsTr("Start") }
		MenuItem { id: entry; text: player.name; contentItem: Text { text: entry.text; textFormat: Text.PlainText } }
		C.RadioButton { text: player.name }
	'''
	bad = [
		'Text { text: player.name }',
		'QQC.Label { text: qsTr("%1 is here").arg(player.name) }',
		'Text { text: on ? qsTr("On") : player.name }',
		'Text { text: "a" + player.name }',
		'Text { text: player.name; textFormat: Text.AutoText }',
		'Text { text: qsTr(player.name) }',
		'Text {\n\tid: words\n\tcolor: "red"\n}',
		'component Words: Text { color: "red" }',
		'Text { text: { return "a"; } }',
		'Text { text: player.name; Text { textFormat: Text.PlainText; text: "a" } }',
		'Text {\n\ttext: on\n\t\t? "a"\n\t\t: player.name\n\tcolor: "red"\n}',
		'MenuItem { text: player.name }',
		'C.Button { text: player.name }',
		'C.RadioButton { id: a }\nRadioButton { text: player.name }',
		'TextField { placeholderText: player.name }',
	]
	wrong = [f'{line}: {what}' for line, what in check(good, {'RadioButton'})]
	wrong += [code for code in bad if len(check(code, {'RadioButton'})) != 1]
	for line in wrong:
		print(f'plaintext.py --test: wrong about {line}')
	return 1 if wrong else 0


def main():
	if sys.argv[1:] == ['--test']:
		return test()
	folder = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[2] / 'gui/src/qml'
	files, bad, drawn = sorted(folder.rglob('*.qml')), 0, drawn_controls(folder)
	for path in files:
		for line, what in check(path.read_text(encoding='utf-8'), drawn, path.name in OWN_WORDS):
			bad += 1
			print(f'{path}:{line}: {what}')
	print(f'{len(files)} QML files read, {bad} places leave it to Qt how their words are read')
	return 1 if bad or not files else 0


if __name__ == '__main__':
	sys.exit(main())
