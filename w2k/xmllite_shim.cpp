// CreateXmlWriter and CreateXmlReader for the Windows 2000 build, in place of
// xmllite.dll (see xmllite_shim.h).
//
// The writer produces the bytes XmlLite produces for what xml.cpp writes:
// UTF-8 without BOM, declaration `<?xml version="1.0" encoding="UTF-8"?>`,
// CRLF line ends, two spaces of indentation, `<a />` for an empty element,
// the escaping of XmlLite (text: & < > and newlines as CRLF; attributes:
// & < " and tab, CR, LF as character references). w2k/test/xmllite_test.cpp
// compares it with the real XmlLite.
//
// The reader returns the nodes XmlLite returns for a UTF-8 or UTF-16 file
// without DTD entities: Element (with attributes, IsEmptyElement), Text,
// CDATA, Whitespace, EndElement, Comment, ProcessingInstruction,
// DocumentType, XmlDeclaration; line ends and attribute values normalized as
// the XML specification says. Names and values stay valid until the reader
// is released (xml.cpp keeps a name from an earlier node).
#include <windows.h>
#include <ole2.h>
#include <xmllite.h>
#include <string>
#include <vector>
#include <new>

namespace {

// HRESULTs of XmlLite (xmllite.h, XmlError)
const HRESULT XML_E_INPUTEND = (HRESULT)0xC00CEE01; // MX_E_INPUTEND
const HRESULT XML_E_ENCODING = (HRESULT)0xC00CEE02; // MX_E_ENCODING
const HRESULT XML_E_SYNTAX = (HRESULT)0xC00CEE20;   // WC_E_WC
const HRESULT XML_E_ELEMENTMATCH = (HRESULT)0xC00CEE3B; // WC_E_ELEMENTMATCH
const HRESULT XML_E_STATE = (HRESULT)0xC00CEF02;    // WR_E_INVALIDACTION

template <class I>
class ComBase : public I {
public:
	ComBase() : refs(1) {}
	virtual ~ComBase() {}
	HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) {
		if (!ppv) return E_POINTER;
		if (IsEqualIID(riid, __uuidof(IUnknown)) || IsEqualIID(riid, __uuidof(I))) {
			*ppv = static_cast<I*>(this);
			AddRef();
			return S_OK;
		}
		*ppv = NULL;
		return E_NOINTERFACE;
	}
	ULONG STDMETHODCALLTYPE AddRef() { return (ULONG)InterlockedIncrement(&refs); }
	ULONG STDMETHODCALLTYPE Release() {
		LONG n = InterlockedDecrement(&refs);
		if (n == 0) delete this;
		return (ULONG)n;
	}
private:
	LONG refs;
};

// The stream of SHCreateStreamOnFileW on XP answers IStream but not
// ISequentialStream (seen on the XP SP3 VM, E_NOINTERFACE): ask IStream first.
HRESULT query_stream(IUnknown* object, ISequentialStream** stream)
{
	IStream* full = NULL;
	if (SUCCEEDED(object->QueryInterface(__uuidof(IStream), (void**)&full))) {
		*stream = full;
		return S_OK;
	}
	return object->QueryInterface(__uuidof(ISequentialStream), (void**)stream);
}

std::string to_utf8(const std::wstring& s)
{
	if (s.empty()) return std::string();
	int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), NULL, 0, NULL, NULL);
	std::string out(n > 0 ? n : 0, '\0');
	if (n > 0) {
		WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], n, NULL, NULL);
	}
	return out;
}

// ---------------------------------------------------------------- writer

class Writer : public ComBase<IXmlWriter> {
public:
	Writer() : out_stream(NULL), indent(FALSE), bom(FALSE), omit_decl(FALSE),
		tag_open(false), written(false) {}
	~Writer() {
		Flush();
		if (out_stream) out_stream->Release();
	}

	HRESULT STDMETHODCALLTYPE SetOutput(IUnknown* output) {
		if (out_stream) out_stream->Release();
		out_stream = NULL;
		buf.clear();
		stack.clear();
		tag_open = written = false;
		if (!output) return S_OK;
		return query_stream(output, &out_stream);
	}
	HRESULT STDMETHODCALLTYPE GetProperty(UINT property, LONG_PTR* value) {
		if (!value) return E_INVALIDARG;
		switch (property) {
		case XmlWriterProperty_Indent: *value = indent; return S_OK;
		case XmlWriterProperty_ByteOrderMark: *value = bom; return S_OK;
		case XmlWriterProperty_OmitXmlDeclaration: *value = omit_decl; return S_OK;
		default: return E_NOTIMPL;
		}
	}
	HRESULT STDMETHODCALLTYPE SetProperty(UINT property, LONG_PTR value) {
		switch (property) {
		case XmlWriterProperty_Indent: indent = (BOOL)value; return S_OK;
		case XmlWriterProperty_ByteOrderMark: bom = (BOOL)value; return S_OK;
		case XmlWriterProperty_OmitXmlDeclaration: omit_decl = (BOOL)value; return S_OK;
		default: return E_NOTIMPL;
		}
	}
	HRESULT STDMETHODCALLTYPE WriteStartDocument(XmlStandalone standalone) {
		if (written || omit_decl) return omit_decl ? S_OK : XML_E_STATE;
		buf += L"<?xml version=\"1.0\" encoding=\"UTF-8\"";
		if (standalone == XmlStandalone_Yes) buf += L" standalone=\"yes\"";
		else if (standalone == XmlStandalone_No) buf += L" standalone=\"no\"";
		buf += L"?>";
		written = true;
		return S_OK;
	}
	HRESULT STDMETHODCALLTYPE WriteDocType(LPCWSTR name, LPCWSTR public_id,
		LPCWSTR system_id, LPCWSTR subset) {
		if (!name || !stack.empty()) return XML_E_STATE;
		new_line(0);
		buf += L"<!DOCTYPE ";
		buf += name;
		if (public_id) {
			buf += L" PUBLIC \"";
			buf += public_id;
			buf += L"\" \"";
			buf += system_id ? system_id : L"";
			buf += L"\"";
		}
		else if (system_id) {
			buf += L" SYSTEM \"";
			buf += system_id;
			buf += L"\"";
		}
		if (subset) {
			buf += L" [";
			buf += subset;
			buf += L"]";
		}
		buf += L">";
		written = true;
		return S_OK;
	}
	HRESULT STDMETHODCALLTYPE WriteStartElement(LPCWSTR prefix, LPCWSTR local_name,
		LPCWSTR namespace_uri) {
		if (!local_name || (prefix && *prefix) || (namespace_uri && *namespace_uri)) {
			return E_NOTIMPL; // xml.cpp uses no namespaces
		}
		close_tag();
		if (!stack.empty()) stack.back().has_child = true;
		if (stack.empty() || !stack.back().has_text) new_line(stack.size());
		buf += L"<";
		buf += local_name;
		Frame f;
		f.name = local_name;
		stack.push_back(f);
		tag_open = written = true;
		return S_OK;
	}
	HRESULT STDMETHODCALLTYPE WriteAttributeString(LPCWSTR prefix, LPCWSTR local_name,
		LPCWSTR namespace_uri, LPCWSTR value) {
		if (!local_name || (prefix && *prefix) || (namespace_uri && *namespace_uri)) {
			return E_NOTIMPL;
		}
		if (!tag_open) return XML_E_STATE;
		buf += L" ";
		buf += local_name;
		buf += L"=\"";
		for (const WCHAR* c = value ? value : L""; *c; c++) {
			switch (*c) {
			case L'&': buf += L"&amp;"; break;
			case L'<': buf += L"&lt;"; break;
			case L'"': buf += L"&quot;"; break;
			case L'\t': buf += L"&#x9;"; break;
			case L'\n': buf += L"&#xA;"; break;
			case L'\r': buf += L"&#xD;"; break;
			default: buf += *c; break;
			}
		}
		buf += L"\"";
		return S_OK;
	}
	HRESULT STDMETHODCALLTYPE WriteString(LPCWSTR text) {
		if (stack.empty()) return XML_E_STATE;
		close_tag();
		stack.back().has_text = true;
		for (const WCHAR* c = text ? text : L""; *c; c++) {
			switch (*c) {
			case L'&': buf += L"&amp;"; break;
			case L'<': buf += L"&lt;"; break;
			case L'>': buf += L"&gt;"; break;
			case L'\r':
				if (c[1] == L'\n') c++;
				buf += L"\r\n";
				break;
			case L'\n': buf += L"\r\n"; break;
			default: buf += *c; break;
			}
		}
		return S_OK;
	}
	HRESULT STDMETHODCALLTYPE WriteEndElement() {
		if (stack.empty()) return XML_E_STATE;
		Frame f = stack.back();
		stack.pop_back();
		if (tag_open) {
			buf += L" />";
			tag_open = false;
			return S_OK;
		}
		if (f.has_child && !f.has_text) new_line(stack.size());
		buf += L"</";
		buf += f.name;
		buf += L">";
		return S_OK;
	}
	HRESULT STDMETHODCALLTYPE WriteEndDocument() {
		while (!stack.empty()) {
			HRESULT hr = WriteEndElement();
			if (FAILED(hr)) return hr;
		}
		return S_OK;
	}
	HRESULT STDMETHODCALLTYPE Flush() {
		if (!out_stream || buf.empty()) return S_OK;
		std::string bytes = to_utf8(buf);
		if (bom && !bom_written) bytes.insert(0, "\xEF\xBB\xBF");
		bom_written = true;
		buf.clear();
		ULONG done = 0;
		HRESULT hr = out_stream->Write(bytes.data(), (ULONG)bytes.size(), &done);
		if (FAILED(hr)) return hr;
		return done == bytes.size() ? S_OK : STG_E_MEDIUMFULL;
	}

	// not used by xml.cpp
	HRESULT STDMETHODCALLTYPE WriteAttributes(IXmlReader*, WINBOOL) { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE WriteCData(LPCWSTR) { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE WriteCharEntity(WCHAR) { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE WriteChars(const WCHAR*, UINT) { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE WriteComment(LPCWSTR) { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE WriteElementString(LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR) { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE WriteEntityRef(LPCWSTR) { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE WriteFullEndElement() { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE WriteName(LPCWSTR) { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE WriteNmToken(LPCWSTR) { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE WriteNode(IXmlReader*, WINBOOL) { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE WriteNodeShallow(IXmlReader*, WINBOOL) { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE WriteProcessingInstruction(LPCWSTR, LPCWSTR) { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE WriteQualifiedName(LPCWSTR, LPCWSTR) { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE WriteRaw(LPCWSTR) { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE WriteRawChars(const WCHAR*, UINT) { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE WriteSurrogateCharEntity(WCHAR, WCHAR) { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE WriteWhitespace(LPCWSTR) { return E_NOTIMPL; }

private:
	struct Frame {
		std::wstring name;
		bool has_child;
		bool has_text;
		Frame() : has_child(false), has_text(false) {}
	};
	void close_tag() {
		if (tag_open) {
			buf += L">";
			tag_open = false;
		}
	}
	// with indentation, every node but the first starts on a new line
	void new_line(size_t depth) {
		if (!indent || !written) return;
		buf += L"\r\n";
		buf.append(depth * 2, L' ');
	}

	ISequentialStream* out_stream;
	BOOL indent, bom, omit_decl;
	bool bom_written = false;
	bool tag_open, written;
	std::wstring buf;
	std::vector<Frame> stack;
};

// ---------------------------------------------------------------- reader

struct Attr {
	std::wstring name, value;
};

struct Node {
	XmlNodeType type;
	std::wstring name, value;
	std::vector<Attr> attrs;
	bool empty;
	UINT depth;
};

bool is_space(WCHAR c)
{
	return c == L' ' || c == L'\t' || c == L'\n' || c == L'\r';
}

bool is_name_char(WCHAR c)
{
	return !is_space(c) && c != L'/' && c != L'>' && c != L'=' && c != L'<'
		&& c != L'"' && c != L'\'' && c != L'?' && c != 0;
}

bool equal_nocase(const std::string& a, const char* b)
{
	return lstrcmpiA(a.c_str(), b) == 0;
}

// The text of the document, decoded and with line ends normalized (XML 1.0
// section 2.11). UTF-8 (with or without BOM) and UTF-16LE with BOM.
HRESULT decode(const std::string& bytes, std::wstring* text)
{
	std::wstring raw;
	size_t start = 0;
	if (bytes.size() >= 2 && (unsigned char)bytes[0] == 0xFF && (unsigned char)bytes[1] == 0xFE) {
		raw.assign((const WCHAR*)(bytes.data() + 2), (bytes.size() - 2) / 2);
	}
	else {
		if (bytes.size() >= 3 && bytes.compare(0, 3, "\xEF\xBB\xBF") == 0) start = 3;
		else if (bytes.compare(0, 5, "<?xml") == 0) {
			// an encoding other than UTF-8 is not supported
			size_t end = bytes.find("?>");
			size_t enc = bytes.find("encoding", 0);
			if (end != std::string::npos && enc != std::string::npos && enc < end) {
				size_t q = bytes.find_first_of("\"'", enc);
				if (q != std::string::npos && q < end) {
					size_t q2 = bytes.find(bytes[q], q + 1);
					std::string name = bytes.substr(q + 1, q2 - q - 1);
					if (!equal_nocase(name, "UTF-8") && !equal_nocase(name, "UTF8")) {
						return XML_E_ENCODING;
					}
				}
			}
		}
		int n = (int)(bytes.size() - start);
		if (n > 0) {
			int len = MultiByteToWideChar(CP_UTF8, 0, bytes.data() + start, n, NULL, 0);
			if (len <= 0) return XML_E_ENCODING;
			raw.resize(len);
			MultiByteToWideChar(CP_UTF8, 0, bytes.data() + start, n, &raw[0], len);
		}
	}
	text->clear();
	text->reserve(raw.size());
	for (size_t i = 0; i < raw.size(); i++) {
		if (raw[i] == L'\r') {
			if (i + 1 < raw.size() && raw[i + 1] == L'\n') i++;
			*text += L'\n';
		}
		else {
			*text += raw[i];
		}
	}
	return S_OK;
}

class Parser {
public:
	Parser(const std::wstring& t, std::vector<Node>* n) : s(t), pos(0), nodes(n) {}

	// Fills the nodes; returns S_OK, or the error XmlLite would return once
	// Read gets past the nodes before it.
	HRESULT run() {
		std::vector<std::wstring> open;
		bool root_done = false;
		while (pos < s.size()) {
			HRESULT hr;
			if (s[pos] != L'<') {
				hr = text(open.size(), open.empty());
			}
			else if (starts(L"<?")) {
				hr = pi(open.size());
			}
			else if (starts(L"<!--")) {
				hr = until(L"-->", 4, XmlNodeType_Comment, open.size());
			}
			else if (starts(L"<![CDATA[")) {
				if (open.empty()) return XML_E_SYNTAX;
				hr = until(L"]]>", 9, XmlNodeType_CDATA, open.size());
			}
			else if (starts(L"<!DOCTYPE")) {
				if (!open.empty() || root_done) return XML_E_SYNTAX;
				hr = doctype();
			}
			else if (starts(L"</")) {
				pos += 2;
				std::wstring name = read_name();
				skip_space();
				if (!open.empty() && !name.empty() && open.back() != name) {
					return XML_E_ELEMENTMATCH;
				}
				if (name.empty() || open.empty() || !take(L'>')) {
					return pos >= s.size() ? XML_E_INPUTEND : XML_E_SYNTAX;
				}
				open.pop_back();
				Node n = make(XmlNodeType_EndElement, open.size());
				n.name = name;
				nodes->push_back(n);
				if (open.empty()) root_done = true;
				hr = S_OK;
			}
			else {
				if (root_done) return XML_E_SYNTAX;
				hr = element(&open);
				if (SUCCEEDED(hr) && open.empty()) root_done = true;
			}
			if (FAILED(hr)) return hr;
		}
		if (!open.empty() || !root_done) return XML_E_INPUTEND;
		return S_OK;
	}

private:
	bool starts(const WCHAR* p) const {
		return s.compare(pos, wcslen(p), p) == 0;
	}
	bool take(WCHAR c) {
		if (pos < s.size() && s[pos] == c) {
			pos++;
			return true;
		}
		return false;
	}
	void skip_space() {
		while (pos < s.size() && is_space(s[pos])) pos++;
	}
	std::wstring read_name() {
		size_t b = pos;
		while (pos < s.size() && is_name_char(s[pos])) pos++;
		return s.substr(b, pos - b);
	}
	static Node make(XmlNodeType type, size_t depth) {
		Node n;
		n.type = type;
		n.empty = false;
		n.depth = (UINT)depth;
		return n;
	}
	// &...; at pos (just after '&'): appends the character(s)
	HRESULT entity(std::wstring* out) {
		size_t semi = s.find(L';', pos);
		if (semi == std::wstring::npos) return XML_E_INPUTEND;
		std::wstring e = s.substr(pos, semi - pos);
		pos = semi + 1;
		if (e == L"amp") *out += L'&';
		else if (e == L"lt") *out += L'<';
		else if (e == L"gt") *out += L'>';
		else if (e == L"quot") *out += L'"';
		else if (e == L"apos") *out += L'\'';
		else if (e.size() > 1 && e[0] == L'#') {
			unsigned long v = 0;
			bool hex = e[1] == L'x';
			size_t i = hex ? 2 : 1;
			if (i >= e.size()) return XML_E_SYNTAX;
			for (; i < e.size(); i++) {
				WCHAR c = e[i];
				unsigned d;
				if (c >= L'0' && c <= L'9') d = c - L'0';
				else if (hex && c >= L'a' && c <= L'f') d = c - L'a' + 10;
				else if (hex && c >= L'A' && c <= L'F') d = c - L'A' + 10;
				else return XML_E_SYNTAX;
				v = v * (hex ? 16 : 10) + d;
				if (v > 0x10FFFF) return XML_E_SYNTAX;
			}
			if (v == 0) return XML_E_SYNTAX;
			if (v >= 0x10000) {
				v -= 0x10000;
				*out += (WCHAR)(0xD800 + (v >> 10));
				*out += (WCHAR)(0xDC00 + (v & 0x3FF));
			}
			else {
				*out += (WCHAR)v;
			}
		}
		else {
			return XML_E_SYNTAX; // no DTD entities
		}
		return S_OK;
	}
	HRESULT text(size_t depth, bool outside_root) {
		std::wstring value;
		bool blank = true;
		while (pos < s.size() && s[pos] != L'<') {
			WCHAR c = s[pos++];
			if (c == L'&') {
				HRESULT hr = entity(&value);
				if (FAILED(hr)) return hr;
				blank = false;
			}
			else {
				if (!is_space(c)) blank = false;
				value += c;
			}
		}
		if (outside_root && !blank) return XML_E_SYNTAX;
		Node n = make(blank ? XmlNodeType_Whitespace : XmlNodeType_Text, depth);
		n.value = value;
		nodes->push_back(n);
		return S_OK;
	}
	HRESULT until(const WCHAR* end, size_t skip, XmlNodeType type, size_t depth) {
		size_t e = s.find(end, pos + skip);
		if (e == std::wstring::npos) return XML_E_INPUTEND;
		Node n = make(type, depth);
		n.value = s.substr(pos + skip, e - pos - skip);
		nodes->push_back(n);
		pos = e + wcslen(end);
		return S_OK;
	}
	HRESULT pi(size_t depth) {
		size_t e = s.find(L"?>", pos);
		if (e == std::wstring::npos) return XML_E_INPUTEND;
		pos += 2;
		std::wstring target = read_name();
		bool decl = target == L"xml";
		if (decl && (pos - target.size() - 2 != 0 || !nodes->empty())) return XML_E_SYNTAX;
		Node n = make(decl ? XmlNodeType_XmlDeclaration : XmlNodeType_ProcessingInstruction, depth);
		n.name = target;
		skip_space();
		if (!decl) n.value = s.substr(pos, e - pos);
		nodes->push_back(n);
		pos = e + 2;
		return S_OK;
	}
	HRESULT doctype() {
		pos += 9;
		skip_space();
		Node n = make(XmlNodeType_DocumentType, 0);
		n.name = read_name();
		WCHAR quote = 0;
		int bracket = 0;
		for (; pos < s.size(); pos++) {
			WCHAR c = s[pos];
			if (quote) {
				if (c == quote) quote = 0;
			}
			else if (c == L'"' || c == L'\'') quote = c;
			else if (c == L'[') bracket++;
			else if (c == L']') bracket--;
			else if (c == L'>' && bracket == 0) {
				pos++;
				nodes->push_back(n);
				return S_OK;
			}
		}
		return XML_E_INPUTEND;
	}
	HRESULT element(std::vector<std::wstring>* open) {
		pos++;
		Node n = make(XmlNodeType_Element, open->size());
		n.name = read_name();
		if (n.name.empty()) return XML_E_SYNTAX;
		for (;;) {
			bool space = pos < s.size() && is_space(s[pos]);
			skip_space();
			if (pos >= s.size()) return XML_E_INPUTEND;
			if (take(L'>')) break;
			if (starts(L"/>")) {
				pos += 2;
				n.empty = true;
				break;
			}
			if (!space) return XML_E_SYNTAX;
			Attr a;
			a.name = read_name();
			skip_space();
			if (a.name.empty() || !take(L'=')) return XML_E_SYNTAX;
			skip_space();
			if (pos >= s.size()) return XML_E_INPUTEND;
			WCHAR q = s[pos];
			if (q != L'"' && q != L'\'') return XML_E_SYNTAX;
			pos++;
			for (;;) {
				if (pos >= s.size()) return XML_E_INPUTEND;
				WCHAR c = s[pos++];
				if (c == q) break;
				if (c == L'<') return XML_E_SYNTAX;
				if (c == L'&') {
					HRESULT hr = entity(&a.value);
					if (FAILED(hr)) return hr;
				}
				else if (c == L'\t' || c == L'\n') {
					a.value += L' '; // attribute value normalization
				}
				else {
					a.value += c;
				}
			}
			for (size_t i = 0; i < n.attrs.size(); i++) {
				if (n.attrs[i].name == a.name) return XML_E_SYNTAX;
			}
			n.attrs.push_back(a);
		}
		nodes->push_back(n);
		if (!n.empty) open->push_back(n.name);
		return S_OK;
	}

	const std::wstring& s;
	size_t pos;
	std::vector<Node>* nodes;
};

class Reader : public ComBase<IXmlReader> {
public:
	Reader() : current(-1), attr(-1), error(S_OK), loaded(false) {}

	HRESULT STDMETHODCALLTYPE SetInput(IUnknown* input) {
		nodes.clear();
		current = attr = -1;
		error = S_OK;
		loaded = false;
		if (!input) return S_OK;
		ISequentialStream* stream = NULL;
		HRESULT hr = query_stream(input, &stream);
		if (FAILED(hr)) return hr;
		std::string bytes;
		char chunk[65536];
		for (;;) {
			ULONG got = 0;
			hr = stream->Read(chunk, sizeof(chunk), &got);
			if (FAILED(hr)) break;
			bytes.append(chunk, got);
			if (hr != S_OK || got == 0) {
				hr = S_OK;
				break;
			}
		}
		stream->Release();
		if (FAILED(hr)) return hr;
		std::wstring text;
		error = decode(bytes, &text);
		if (SUCCEEDED(error)) {
			Parser p(text, &nodes);
			error = p.run();
		}
		loaded = true;
		return S_OK;
	}
	HRESULT STDMETHODCALLTYPE GetProperty(UINT, LONG_PTR*) { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE SetProperty(UINT property, LONG_PTR) {
		// DtdProcessing_Parse: there are no DTD entities to expand here
		return property <= _XmlReaderProperty_Last ? S_OK : E_INVALIDARG;
	}
	HRESULT STDMETHODCALLTYPE Read(XmlNodeType* type) {
		if (!loaded) return E_UNEXPECTED;
		attr = -1;
		if (current + 1 < (int)nodes.size()) {
			current++;
			if (type) *type = nodes[current].type;
			return S_OK;
		}
		current = (int)nodes.size();
		if (type) *type = XmlNodeType_None;
		return FAILED(error) ? error : S_FALSE;
	}
	HRESULT STDMETHODCALLTYPE GetNodeType(XmlNodeType* type) {
		if (!type) return E_INVALIDARG;
		*type = !on_node() ? XmlNodeType_None
			: attr >= 0 ? XmlNodeType_Attribute : nodes[current].type;
		return S_OK;
	}
	HRESULT STDMETHODCALLTYPE MoveToFirstAttribute() {
		if (!on_node() || nodes[current].attrs.empty()) return S_FALSE;
		attr = 0;
		return S_OK;
	}
	HRESULT STDMETHODCALLTYPE MoveToNextAttribute() {
		if (!on_node()) return S_FALSE;
		if (attr + 1 >= (int)nodes[current].attrs.size()) return S_FALSE;
		attr++;
		return S_OK;
	}
	HRESULT STDMETHODCALLTYPE MoveToElement() {
		if (!on_node() || attr < 0) return S_FALSE;
		attr = -1;
		return S_OK;
	}
	HRESULT STDMETHODCALLTYPE GetLocalName(LPCWSTR* name, UINT* length) {
		const std::wstring& n = !on_node() ? empty
			: attr >= 0 ? nodes[current].attrs[attr].name
			: has_name() ? nodes[current].name : empty;
		return give(n, name, length);
	}
	HRESULT STDMETHODCALLTYPE GetQualifiedName(LPCWSTR* name, UINT* length) {
		return GetLocalName(name, length);
	}
	HRESULT STDMETHODCALLTYPE GetValue(LPCWSTR* value, UINT* length) {
		const std::wstring& v = !on_node() ? empty
			: attr >= 0 ? nodes[current].attrs[attr].value : nodes[current].value;
		return give(v, value, length);
	}
	HRESULT STDMETHODCALLTYPE GetNamespaceUri(LPCWSTR* uri, UINT* length) {
		return give(empty, uri, length);
	}
	HRESULT STDMETHODCALLTYPE GetPrefix(LPCWSTR* prefix, UINT* length) {
		return give(empty, prefix, length);
	}
	WINBOOL STDMETHODCALLTYPE IsDefault() { return FALSE; }
	WINBOOL STDMETHODCALLTYPE IsEmptyElement() {
		return on_node() && attr < 0 && nodes[current].empty;
	}
	HRESULT STDMETHODCALLTYPE GetAttributeCount(UINT* count) {
		if (!count) return E_INVALIDARG;
		*count = on_node() && nodes[current].type == XmlNodeType_Element
			? (UINT)nodes[current].attrs.size() : 0;
		return S_OK;
	}
	HRESULT STDMETHODCALLTYPE GetDepth(UINT* depth) {
		if (!depth) return E_INVALIDARG;
		*depth = on_node() ? nodes[current].depth + (attr >= 0 ? 1 : 0) : 0;
		return S_OK;
	}
	WINBOOL STDMETHODCALLTYPE IsEOF() { return loaded && current >= (int)nodes.size(); }

	// not used by xml.cpp
	HRESULT STDMETHODCALLTYPE MoveToAttributeByName(LPCWSTR, LPCWSTR) { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE ReadValueChunk(WCHAR*, UINT, UINT*) { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetBaseUri(LPCWSTR*, UINT*) { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetLineNumber(UINT*) { return E_NOTIMPL; }
	HRESULT STDMETHODCALLTYPE GetLinePosition(UINT*) { return E_NOTIMPL; }

private:
	bool on_node() const { return current >= 0 && current < (int)nodes.size(); }
	bool has_name() const {
		XmlNodeType t = nodes[current].type;
		return t == XmlNodeType_Element || t == XmlNodeType_EndElement
			|| t == XmlNodeType_ProcessingInstruction || t == XmlNodeType_DocumentType
			|| t == XmlNodeType_XmlDeclaration;
	}
	static HRESULT give(const std::wstring& s, LPCWSTR* p, UINT* length) {
		if (!p) return E_INVALIDARG;
		*p = s.c_str();
		if (length) *length = (UINT)s.size();
		return S_OK;
	}

	std::vector<Node> nodes;
	std::wstring empty;
	int current, attr;
	HRESULT error;
	bool loaded;
};

template <class T>
HRESULT create(REFIID riid, void** ppv)
{
	if (!ppv) return E_INVALIDARG;
	*ppv = NULL;
	T* object = new (std::nothrow) T();
	if (!object) return E_OUTOFMEMORY;
	HRESULT hr = object->QueryInterface(riid, ppv);
	object->Release();
	return hr;
}

} // namespace

extern "C" HRESULT WINAPI CreateXmlWriter(REFIID riid, void** ppv, IMalloc*)
{
	return create<Writer>(riid, ppv);
}

extern "C" HRESULT WINAPI CreateXmlReader(REFIID riid, void** ppv, IMalloc*)
{
	return create<Reader>(riid, ppv);
}
