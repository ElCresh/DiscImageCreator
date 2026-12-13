// Drives IXmlWriter and IXmlReader the way DiscImageCreator's xml.cpp does,
// plus awkward values, so that the real XmlLite (linked with -lxmllite) and
// w2k/xmllite_shim.cpp can be compared byte for byte.
//
//   xmllite_test write OUT.dat         the writer test
//   xmllite_test read IN.xml OUT.txt   every node the reader returns
#include <windows.h>
#include <shlwapi.h>
#include <stdio.h>
#include <wchar.h>
#include <xmllite.h>

#define CHECK(x) do { HRESULT hr_ = (x); if (FAILED(hr_)) { \
	fprintf(stderr, "%s:%d: %s = 0x%08lx\n", __FILE__, __LINE__, #x, \
		(unsigned long)hr_); return 1; } } while (0)

static int test_write(const wchar_t* out)
{
	IStream* stream = NULL;
	IXmlWriter* w = NULL;
	CHECK(CreateXmlWriter(__uuidof(IXmlWriter), (void**)&w, 0));
	CHECK(SHCreateStreamOnFileW(out, STGM_CREATE | STGM_WRITE, &stream));
	CHECK(w->SetOutput(stream));
	CHECK(w->SetProperty(XmlWriterProperty_Indent, TRUE));
	CHECK(w->WriteStartDocument(XmlStandalone_Omit));
	CHECK(w->WriteDocType(L"datafile",
		L"-//Logiqx//DTD ROM Management Datafile//EN",
		L"http://www.logiqx.com/Dats/datafile.dtd", NULL));
	CHECK(w->WriteStartElement(NULL, L"datafile", NULL));
	CHECK(w->WriteStartElement(NULL, L"header", NULL));
	CHECK(w->WriteStartElement(NULL, L"name", NULL));
	CHECK(w->WriteString(L"-insert name-"));
	CHECK(w->WriteEndElement());
	CHECK(w->WriteStartElement(NULL, L"description", NULL));
	CHECK(w->WriteString(L"-insert description-"));
	CHECK(w->WriteEndElement());
	CHECK(w->WriteEndElement());
	// a game whose name has everything that needs escaping
	CHECK(w->WriteStartElement(NULL, L"game", NULL));
	CHECK(w->WriteAttributeString(NULL, L"name", NULL,
		L"a&b<c>d\"e'f \x00e9\x00e8 \x65e5\x672c \t tab\r\ncrlf\nlf\rcr ]]> end"));
	CHECK(w->WriteStartElement(NULL, L"category", NULL));
	CHECK(w->WriteString(L"Games"));
	CHECK(w->WriteEndElement());
	CHECK(w->WriteStartElement(NULL, L"description", NULL));
	CHECK(w->WriteString(
		L"a&b<c>d\"e'f \x00e9\x00e8 \x65e5\x672c \t tab\r\ncrlf\nlf\rcr ]]> end"));
	CHECK(w->WriteEndElement());
	CHECK(w->WriteStartElement(NULL, L"rom", NULL));
	CHECK(w->WriteAttributeString(NULL, L"name", NULL, L"Disc (Track 1).bin"));
	CHECK(w->WriteAttributeString(NULL, L"size", NULL, L"1474560"));
	CHECK(w->WriteAttributeString(NULL, L"crc", NULL, L"0123abcd"));
	CHECK(w->WriteEndElement());
	CHECK(w->WriteStartElement(NULL, L"rom", NULL));
	CHECK(w->WriteAttributeString(NULL, L"name", NULL, L"second.bin"));
	CHECK(w->WriteEndElement());
	// an element with text, then an empty one, then whitespace-only text
	CHECK(w->WriteStartElement(NULL, L"empty", NULL));
	CHECK(w->WriteEndElement());
	CHECK(w->WriteStartElement(NULL, L"blank", NULL));
	CHECK(w->WriteString(L""));
	CHECK(w->WriteEndElement());
	CHECK(w->WriteStartElement(NULL, L"spaces", NULL));
	CHECK(w->WriteString(L"\n\t  "));
	CHECK(w->WriteEndElement());
	CHECK(w->WriteEndElement());
	// left open on purpose: WriteEndDocument closes datafile
	CHECK(w->WriteEndDocument());
	CHECK(w->Flush());
	w->Release();
	stream->Release();
	return 0;
}

static void put(FILE* f, const wchar_t* s)
{
	char buf[8192];
	int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, buf, sizeof(buf), NULL, NULL);
	if (n > 0) {
		for (char* p = buf; *p; p++) {
			if (*p == '\r') fputs("\\r", f);
			else if (*p == '\n') fputs("\\n", f);
			else if (*p == '\t') fputs("\\t", f);
			else fputc(*p, f);
		}
	}
}

static int test_read(const wchar_t* in, const wchar_t* out)
{
	IStream* stream = NULL;
	IXmlReader* r = NULL;
	FILE* f = _wfopen(out, L"wb");
	if (!f) return 1;
	CHECK(SHCreateStreamOnFileW(in, STGM_READ, &stream));
	CHECK(CreateXmlReader(__uuidof(IXmlReader), (void**)&r, 0));
	CHECK(r->SetInput(stream));
	CHECK(r->SetProperty(XmlReaderProperty_DtdProcessing, DtdProcessing_Parse));
	XmlNodeType t;
	HRESULT hr;
	// names kept from earlier nodes, as xml.cpp keeps pwszLocalName
	LPCWSTR lastElement = NULL;
	while ((hr = r->Read(&t)) == S_OK) {
		LPCWSTR name = NULL, value = NULL;
		// xml.cpp only acts on these three node types
		if (t != XmlNodeType_Element && t != XmlNodeType_Text && t != XmlNodeType_EndElement) continue;
		fprintf(f, "node %d", (int)t);
		switch (t) {
		case XmlNodeType_Element:
			CHECK(r->GetLocalName(&name, NULL));
			lastElement = name;
			fputs(" element ", f);
			put(f, name);
			fprintf(f, " empty=%d", r->IsEmptyElement() ? 1 : 0);
			if (r->MoveToFirstAttribute() == S_OK) {
				do {
					CHECK(r->GetLocalName(&name, NULL));
					CHECK(r->GetValue(&value, NULL));
					fputs(" @", f);
					put(f, name);
					fputs("=[", f);
					put(f, value);
					fputs("]", f);
				} while (r->MoveToNextAttribute() == S_OK);
			}
			break;
		case XmlNodeType_Text:
			CHECK(r->GetValue(&value, NULL));
			fputs(" text [", f);
			put(f, value);
			fputs("] last element ", f);
			put(f, lastElement);
			break;
		case XmlNodeType_EndElement:
			CHECK(r->GetLocalName(&name, NULL));
			fputs(" end ", f);
			put(f, name);
			break;
		default:
			break;
		}
		fputs("\n", f);
	}
	fprintf(f, "result 0x%08lx\n", (unsigned long)hr);
	fclose(f);
	r->Release();
	stream->Release();
	return 0;
}

int wmain(int argc, wchar_t** argv)
{
	CoInitialize(NULL);
	if (argc == 3 && !wcscmp(argv[1], L"write")) return test_write(argv[2]);
	if (argc == 4 && !wcscmp(argv[1], L"read")) return test_read(argv[2], argv[3]);
	fprintf(stderr, "usage: xmllite_test write OUT | read IN OUT\n");
	return 2;
}
