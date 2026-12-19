#ifndef __EMSCRIPTEN__
#include "stdafx.h"
#endif

#include "RFont.h"
#include "RShaderMgr.h"
#ifndef __EMSCRIPTEN__
#include <crtdbg.h>
#include <mbstring.h>
#endif
#include <tchar.h>
#include "MDebug.h"
#include "MProfiler.h"
#include "VertexTypes.h"

#ifdef _USE_GDIPLUS
#include "unknwn.h"
#include "gdiplus.h"
using namespace Gdiplus;
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "Gdi32.lib")
#endif

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <cstring>
#include <cassert>
#include <cwchar>

#ifndef _ASSERT
#define _ASSERT(x) assert(x)
#endif
#ifndef ASSERT
#define ASSERT(x) assert(x)
#endif

// Font info stored as HFONT handle on WASM (cast to/from HFONT)
struct WasmFontInfo {
	char fontName[64];
	int height;
	bool bold;
	bool italic;
};

// Helper: convert a single wchar_t character to UTF-8
static int wchar_to_utf8(const wchar_t* wc, char* out, int outSize) {
	uint32_t cp = (uint32_t)wc[0];
	if (cp < 0x80) {
		out[0] = (char)cp;
		out[1] = 0;
		return 1;
	} else if (cp < 0x800) {
		out[0] = (char)(0xC0 | (cp >> 6));
		out[1] = (char)(0x80 | (cp & 0x3F));
		out[2] = 0;
		return 2;
	} else if (cp < 0x10000) {
		out[0] = (char)(0xE0 | (cp >> 12));
		out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
		out[2] = (char)(0x80 | (cp & 0x3F));
		out[3] = 0;
		return 3;
	} else {
		out[0] = (char)(0xF0 | (cp >> 18));
		out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
		out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
		out[3] = (char)(0x80 | (cp & 0x3F));
		out[4] = 0;
		return 4;
	}
}

// Render a single glyph to a pixel buffer (ARGB u32 format) via Canvas 2D
// Uses 2x oversampling for smoother edges, matching the Mint2/MFontR2 approach.
EM_JS(void, js_rfont_render_glyph, (uint32_t* buffer, int cellSize,
	const char* text, const char* fontName, int fontSize,
	int bold, int outlineStyle, uint32_t colorArg1, uint32_t colorArg2), {
	var txt = UTF8ToString(text);
	var font = UTF8ToString(fontName);
	if (!txt) return;

	// Render at 2x resolution for anti-aliased downsampling
	var oversample = 2;
	var hiSize = cellSize * oversample;

	var cvs = document.createElement('canvas');
	cvs.width = hiSize;
	cvs.height = hiSize;
	var ctx = cvs.getContext('2d');
	ctx.clearRect(0, 0, hiSize, hiSize);

	var fontStr = (bold ? "bold " : "") + (fontSize * oversample) + "px " + font + ", sans-serif";
	ctx.font = fontStr;
	ctx.textBaseline = 'top';

	if (outlineStyle == 0) {
		// White text - color applied via vertex diffuse (D3DTOP_MODULATE)
		// Sub-pixel fattening: thin stroke adds visual weight at small sizes
		ctx.fillStyle = "white";
		ctx.strokeStyle = "white";
		ctx.lineWidth = 0.5 * oversample;
		ctx.lineJoin = 'round';
		ctx.strokeText(txt, 0, 0);
		ctx.fillText(txt, 0, 0);
	} else if (outlineStyle == 1) {
		// Outlined text: stroke with colorArg2, fill with colorArg1
		var r2 = (colorArg2 >> 16) & 0xFF;
		var g2 = (colorArg2 >> 8) & 0xFF;
		var b2 = colorArg2 & 0xFF;
		var a2 = (colorArg2 >> 24) & 0xFF;
		ctx.strokeStyle = "rgba(" + r2 + "," + g2 + "," + b2 + "," + (a2 / 255) + ")";
		ctx.lineWidth = 2 * oversample;
		ctx.lineJoin = 'round';
		ctx.strokeText(txt, 0, 0);

		var r1 = (colorArg1 >> 16) & 0xFF;
		var g1 = (colorArg1 >> 8) & 0xFF;
		var b1 = colorArg1 & 0xFF;
		var a1 = (colorArg1 >> 24) & 0xFF;
		ctx.fillStyle = "rgba(" + r1 + "," + g1 + "," + b1 + "," + (a1 / 255) + ")";
		ctx.fillText(txt, 0, 0);
	} else if (outlineStyle == 2) {
		// Shadow text: shadow with colorArg2 at offset, then main with colorArg1
		var r2 = (colorArg2 >> 16) & 0xFF;
		var g2 = (colorArg2 >> 8) & 0xFF;
		var b2 = colorArg2 & 0xFF;
		var a2 = (colorArg2 >> 24) & 0xFF;
		ctx.fillStyle = "rgba(" + r2 + "," + g2 + "," + b2 + "," + (a2 / 255) + ")";
		ctx.fillText(txt, 1 * oversample, 1 * oversample);

		var r1 = (colorArg1 >> 16) & 0xFF;
		var g1 = (colorArg1 >> 8) & 0xFF;
		var b1 = colorArg1 & 0xFF;
		var a1 = (colorArg1 >> 24) & 0xFF;
		ctx.fillStyle = "rgba(" + r1 + "," + g1 + "," + b1 + "," + (a1 / 255) + ")";
		ctx.fillText(txt, 0, 0);
	} else {
		ctx.fillStyle = "white";
		ctx.strokeStyle = "white";
		ctx.lineWidth = 0.5 * oversample;
		ctx.strokeText(txt, 0, 0);
		ctx.fillText(txt, 0, 0);
	}

	// Downsample to cellSize via browser's built-in interpolation
	var out = document.createElement('canvas');
	out.width = cellSize;
	out.height = cellSize;
	var octx = out.getContext('2d');
	octx.drawImage(cvs, 0, 0, cellSize, cellSize);

	// Read downsampled pixels (RGBA) and convert to D3D9 ARGB format
	var imgData = octx.getImageData(0, 0, cellSize, cellSize);
	var pixels = imgData.data;
	var buf = new Uint32Array(HEAPU8.buffer, buffer, cellSize * cellSize);
	for (var i = 0; i < cellSize * cellSize; i++) {
		var r = pixels[i * 4 + 0];
		var g = pixels[i * 4 + 1];
		var b = pixels[i * 4 + 2];
		var a = pixels[i * 4 + 3];
		buf[i] = (a << 24) | (r << 16) | (g << 8) | b;
	}
});

// Measure character width via Canvas 2D
EM_JS(int, js_rfont_measure_char, (const char* text, const char* fontName,
	int fontSize, int bold), {
	var txt = UTF8ToString(text);
	var font = UTF8ToString(fontName);
	if (!txt) return 0;

	var cvs = document.createElement('canvas');
	var ctx = cvs.getContext('2d');
	var fontStr = (bold ? "bold " : "") + fontSize + "px " + font + ", sans-serif";
	ctx.font = fontStr;
	return Math.ceil(ctx.measureText(txt).width);
});

#endif // __EMSCRIPTEN__

_NAMESPACE_REALSPACE2_BEGIN

constexpr auto RFONT_TEXTURE_SIZE = 512;
constexpr auto RFONT_CELL_SIZE = 32;

#ifdef __EMSCRIPTEN__
// CPU-side shadow of the glyph texture atlas.
// The D3D9 wrapper's LockRect allocates fresh memory (doesn't preserve existing data),
// so we maintain a persistent copy and flush it in EndFont before drawing.
static u32 s_fontTextureData[RFONT_TEXTURE_SIZE * RFONT_TEXTURE_SIZE];
static bool s_fontTextureDirty = false;
#endif

RFontTexture::RFontTexture()
{
	m_pTexture = NULL;
	m_CellInfo = NULL;
	m_pBitmapBits = NULL;
#ifndef __EMSCRIPTEN__
	m_hDC = NULL;
	m_hbmBitmap = NULL;
	m_hPrevBitmap = NULL;
#endif
}

RFontTexture::~RFontTexture()
{
	Destroy();
}

bool RFontTexture::Create()
{
	m_nWidth = RFONT_TEXTURE_SIZE;
	m_nHeight = RFONT_TEXTURE_SIZE;
	HRESULT hr = RGetDevice()->CreateTexture(m_nWidth, m_nHeight, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &m_pTexture, NULL);
	if (hr != D3D_OK) return false;

	m_nX = m_nWidth / RFONT_CELL_SIZE;
	m_nY = m_nHeight / RFONT_CELL_SIZE;

	m_nCell = m_nX * m_nY;
	m_CellInfo = new RFONTTEXTURECELLINFO[m_nCell];
	for (int i = 0; i < m_nCell; i++) {
		m_CellInfo[i].nID = 0;
		m_CellInfo[i].nIndex = i;
		m_PriorityQueue.push_back(&m_CellInfo[i]);
	}

	m_LastUsedID = 0;

#ifndef __EMSCRIPTEN__
	m_hDC = CreateCompatibleDC(NULL);

	BITMAPINFO bmi;
	ZeroMemory(&bmi.bmiHeader, sizeof(BITMAPINFOHEADER));
	bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
	bmi.bmiHeader.biWidth       =  (int)RFONT_CELL_SIZE;
	bmi.bmiHeader.biHeight      = -(int)RFONT_CELL_SIZE;
	bmi.bmiHeader.biPlanes      = 1;
	bmi.bmiHeader.biCompression = BI_RGB;
	bmi.bmiHeader.biBitCount    = 32;

	m_hbmBitmap = CreateDIBSection(m_hDC, &bmi, DIB_RGB_COLORS, (VOID**)&m_pBitmapBits, NULL, 0);
	if (m_pBitmapBits == NULL) {
		DeleteDC(m_hDC);
		return false;
	}

	m_hPrevBitmap = (HBITMAP)SelectObject(m_hDC, m_hbmBitmap);
	SetMapMode(m_hDC, MM_TEXT);
#else
	m_pBitmapBits = new u32[RFONT_CELL_SIZE * RFONT_CELL_SIZE];
	memset(m_pBitmapBits, 0, RFONT_CELL_SIZE * RFONT_CELL_SIZE * sizeof(u32));
	memset(s_fontTextureData, 0, sizeof(s_fontTextureData));
	s_fontTextureDirty = false;
#endif

	return true;
}

void RFontTexture::Destroy()
{
#ifndef __EMSCRIPTEN__
	if (m_hDC) {
		SelectObject(m_hDC, m_hPrevBitmap);
		if (m_hbmBitmap) {
			DeleteObject(m_hbmBitmap);
			m_hbmBitmap = NULL;
		}
		DeleteDC(m_hDC);
		m_hDC = NULL;
	}
#else
	if (m_pBitmapBits) {
		delete[] m_pBitmapBits;
		m_pBitmapBits = NULL;
	}
#endif
	SAFE_RELEASE(m_pTexture);
	SAFE_DELETE_ARRAY(m_CellInfo);
}

static void BlitRect(BYTE* pDest, int x1, int y1, int x2, int y2, int w, int h, u32* pBitmapBits, INT Pitch)
{
	if (pDest == NULL) return;

	int by = 0;
	for (int y = y1; y < y2; y++) {
		u32* pDestTemp = (u32*)(pDest + (y * Pitch));
		int bx = 0;
		for (int x = x1; x < x2; x++) {
			u32 dwPixel = pBitmapBits[(w * by) + bx];
			if (dwPixel & 0x00ffffff)
				dwPixel |= 0xff000000;
			*(pDestTemp + x) = dwPixel;
			bx++;
		}
		by++;
	}
}

bool RFontTexture::UploadTexture(RCHARINFO *pCharInfo, u32* pBitmapBits, int w, int h)
{
	m_LastUsedID++;

	RFONTTEXTURECELLINFO *pInfo = *(m_PriorityQueue.begin());
	pInfo->nID = m_LastUsedID;
	pInfo->itr = m_PriorityQueue.begin();

	int x = pInfo->nIndex % GetCellCountX();
	int y = pInfo->nIndex / GetCellCountX();

	int _x = x * RFONT_CELL_SIZE;
	int _y = y * RFONT_CELL_SIZE;

#ifdef __EMSCRIPTEN__
	// Blit to CPU-side shadow buffer (deferred upload in EndFont)
	// Canvas 2D provides proper ARGB with anti-aliased alpha — copy as-is.
	for (int by = 0; by < h; by++) {
		for (int bx = 0; bx < w; bx++) {
			s_fontTextureData[(_y + by) * RFONT_TEXTURE_SIZE + (_x + bx)] =
				pBitmapBits[RFONT_CELL_SIZE * by + bx];
		}
	}
	s_fontTextureDirty = true;
#else
	D3DLOCKED_RECT d3dlr;
	HRESULT hr = m_pTexture->LockRect(0, &d3dlr, NULL, NULL);
	if (hr != D3D_OK) return false;

	BlitRect((BYTE*)d3dlr.pBits, _x, _y, _x + w, _y + h, RFONT_CELL_SIZE, RFONT_CELL_SIZE, pBitmapBits, d3dlr.Pitch);
	m_pTexture->UnlockRect(0);
#endif

	m_PriorityQueue.splice(m_PriorityQueue.end(), m_PriorityQueue, m_PriorityQueue.begin());

	pCharInfo->nFontTextureID = pInfo->nID;
	pCharInfo->nFontTextureIndex = pInfo->nIndex;
	pCharInfo->nWidth = w;

	return true;
}

bool RFontTexture::IsNeedUpdate(int nIndex, int nID)
{
	if (nIndex == -1) return true;
	if (m_CellInfo[nIndex].nID == nID) {
		m_PriorityQueue.splice(m_PriorityQueue.end(), m_PriorityQueue, m_CellInfo[nIndex].itr);
		return false;
	}
	return true;
}

bool RFontTexture::MakeFontBitmap(HFONT hFont, RCHARINFO *pInfo, const wchar_t* szText,
	int nOutlineStyle, u32 nColorArg1, u32 nColorArg2)
{
#ifdef __EMSCRIPTEN__
	WasmFontInfo* fi = (WasmFontInfo*)hFont;
	char utf8[8];
	wchar_to_utf8(szText, utf8, sizeof(utf8));

	int nWidth = js_rfont_measure_char(utf8, fi->fontName, fi->height, fi->bold);
	if (nWidth > RFONT_CELL_SIZE) nWidth = RFONT_CELL_SIZE;
	if (nWidth <= 0) nWidth = 1;

	memset(m_pBitmapBits, 0, RFONT_CELL_SIZE * RFONT_CELL_SIZE * sizeof(u32));
	js_rfont_render_glyph(m_pBitmapBits, RFONT_CELL_SIZE, utf8, fi->fontName,
		fi->height, fi->bold, nOutlineStyle, nColorArg1, nColorArg2);

	return UploadTexture(pInfo, m_pBitmapBits, nWidth, RFONT_CELL_SIZE);
#else
	HFONT hPrevFont = (HFONT)SelectObject(m_hDC, hFont);

	SIZE size;
	GetTextExtentPoint32W(m_hDC, szText, wcslen(szText), &size);
	int nWidth = min(int(size.cx), RFONT_CELL_SIZE);

#ifdef _USE_GDIPLUS
	Graphics graphics(m_hDC);
	Gdiplus::Font font(m_hDC, hFont);

	graphics.Clear(Color(0, 0, 0, 0));

	const StringFormat* pTypoFormat = StringFormat::GenericTypographic();

	if (nOutlineStyle == 0) {
		SolidBrush solidBrush(Color(255, 255, 255, 255));
		graphics.DrawString(szText, -1, &font, PointF(0.0f, 0.0f), pTypoFormat, &solidBrush);
	}
	else if (nOutlineStyle == 1) {
		GraphicsPath path;
		FontFamily fontFamily;
		font.GetFamily(&fontFamily);

		TEXTMETRIC tm;
		GetTextMetrics(m_hDC, &tm);
		int nHeight = min((int)tm.tmHeight, (int)RFONT_CELL_SIZE - 2);

		path.AddString(szText, -1, &fontFamily, FontStyleBold, Gdiplus::REAL(nHeight), PointF(-1.0f, -1.0f), pTypoFormat);
		graphics.SetSmoothingMode(SmoothingModeAntiAlias);

		Pen pen(Color(nColorArg2), 2.0f);
		graphics.DrawPath(&pen, &path);

		SolidBrush brush(Color((Gdiplus::ARGB)nColorArg1));
		graphics.FillPath((Brush*)&brush, &path);
	}
	else if (nOutlineStyle == 2) {
		SolidBrush solidBrush2(Color((Gdiplus::ARGB)nColorArg2));
		graphics.DrawString(szText, -1, &font, PointF(1.0f, 1.0f), pTypoFormat, &solidBrush2);

		SolidBrush solidBrush1(Color((Gdiplus::ARGB)nColorArg1));
		graphics.DrawString(szText, -1, &font, PointF(0.0f, 0.0f), pTypoFormat, &solidBrush1);

		char chChar = (char)szText[0];
		if ((chChar >= '0') && (chChar <= '9'))
			nWidth++;
	}
#else
	SetTextColor(m_hDC, RGB(255, 255, 255));
	SetBkColor(m_hDC, 0x00000000);
	SetTextAlign(m_hDC, TA_TOP);
	ExtTextOut(m_hDC, 0, 0, ETO_OPAQUE, NULL, szText, _tcslen(szText), NULL);
#endif

	bool bRet = UploadTexture(pInfo, m_pBitmapBits, nWidth, RFONT_CELL_SIZE);
	SelectObject(m_hDC, hPrevFont);
	return bRet;
#endif
}

bool RFontTexture::MakeFontBitmap(HFONT hFont, RCHARINFO *pInfo, const char* szText,
	int nOutlineStyle, u32 nColorArg1, u32 nColorArg2)
{
	wchar_t WideText[256];
#ifdef __EMSCRIPTEN__
	mbstowcs(WideText, szText, 255);
	WideText[255] = 0;
#else
	auto len = MultiByteToWideChar(CP_ACP, 0, szText, -1, WideText, std::size(WideText));
	assert(len != 0);
#endif
	return MakeFontBitmap(hFont, pInfo, WideText, nOutlineStyle, nColorArg1, nColorArg2);
}

int RFontTexture::GetCharWidth(HFONT hFont, const char* szChar)
{
#ifdef __EMSCRIPTEN__
	WasmFontInfo* fi = (WasmFontInfo*)hFont;
	return js_rfont_measure_char(szChar, fi->fontName, fi->height, fi->bold);
#else
	SIZE size;
	HFONT hPrevFont = (HFONT)SelectObject(m_hDC, hFont);
	GetTextExtentPoint32A(m_hDC, szChar, strlen(szChar), &size);
	SelectObject(m_hDC, hPrevFont);
	return size.cx;
#endif
}

int RFontTexture::GetCharWidth(HFONT hFont, const wchar_t* szChar)
{
#ifdef __EMSCRIPTEN__
	WasmFontInfo* fi = (WasmFontInfo*)hFont;
	char utf8[8];
	wchar_to_utf8(szChar, utf8, sizeof(utf8));
	return js_rfont_measure_char(utf8, fi->fontName, fi->height, fi->bold);
#else
	SIZE size;
	HFONT hPrevFont = (HFONT)SelectObject(m_hDC, hFont);
	GetTextExtentPoint32W(m_hDC, szChar, wcslen(szChar), &size);
	SelectObject(m_hDC, hPrevFont);
	return size.cx;
#endif
}

RFontTexture g_FontTexture;

bool RFontCreate()
{
	return g_FontTexture.Create();
}

void RFontDestroy()
{
	g_FontTexture.Destroy();
	RCHARINFO::Release();
}

constexpr auto RFONT_VERTEXCOUNT = 4;
using FONT2DVERTEX = ScreenSpaceColorTexVertex;
constexpr auto D3DFVF_FONT2DVERTEX = ScreenSpaceColorTexFVF;

constexpr auto MAX_FONT_BUFFER = 4000;

static int            g_nFontCount = 0;
static FONT2DVERTEX   g_FontVertexBuffer[4 * MAX_FONT_BUFFER];
static u16            g_FontIndexBuffer[6 * MAX_FONT_BUFFER];

RFont::RFont()
	: m_hFont(0)
	, m_nHeight(0)
	, m_nOutlineStyle(0)
	, m_bAntiAlias(false)
	, m_ColorArg1(0)
	, m_ColorArg2(0)
	, m_pFontTexture(nullptr)
{
}

RFont::~RFont()
{
	Destroy();
}

bool RFont::Create(const TCHAR* szFontName, int nHeight, bool bBold, bool bItalic,
	int nOutlineStyle, int nCacheSize, bool bAntiAlias, u32 nColorArg1, u32 nColorArg2)
{
	m_nOutlineStyle = nOutlineStyle;

#ifndef __EMSCRIPTEN__
	HDC hDC = GetDC(g_hWnd);
	SetMapMode(hDC, MM_TEXT);
	nHeight *= GetDeviceCaps(hDC, LOGPIXELSY);
	nHeight /= 72;
#else
	nHeight *= 90;
	nHeight /= 72;
#endif

	m_nHeight = nHeight;
	m_ColorArg1 = nColorArg1;
	m_ColorArg2 = nColorArg2;
	m_bAntiAlias = bAntiAlias;

	const auto Weight = bBold ? FW_BOLD : FW_NORMAL;
	const auto Italic = static_cast<BOOL>(bItalic);

#ifndef __EMSCRIPTEN__
	m_hFont = CreateFont(
		-nHeight,            // Height
		0,                   // Width
		0,                   // Escapement
		0,                   // Orientation
		Weight,              // Weight
		Italic,              // Italic
		FALSE,               // Underline
		FALSE,               // Strike out
		DEFAULT_CHARSET,     // Char set
		OUT_DEFAULT_PRECIS,  // Out precision
		CLIP_DEFAULT_PRECIS, // Clip precision
		DEFAULT_QUALITY,     // Quality
		DEFAULT_PITCH,       // Pitch and family
		szFontName);         // Face name

	if (m_hFont == NULL)
		return false;
	ReleaseDC(g_hWnd, hDC);
#else
	auto* fi = new WasmFontInfo;
	strncpy(fi->fontName, szFontName, sizeof(fi->fontName) - 1);
	fi->fontName[sizeof(fi->fontName) - 1] = '\0';
	fi->height = nHeight;
	fi->bold = bBold;
	fi->italic = bItalic;
	m_hFont = (HFONT)fi;
#endif

	m_pFontTexture = &g_FontTexture;
	if (m_pFontTexture->GetTexture() == NULL)
		m_pFontTexture->Create();

	ASSERT(nHeight <= RFONT_CELL_SIZE);

	return true;
}

void RFont::Destroy()
{
#ifdef __EMSCRIPTEN__
	if (m_hFont) {
		delete (WasmFontInfo*)m_hFont;
	}
#else
	DeleteObject(m_hFont);
#endif
	m_hFont = NULL;

	while (m_CharInfoMap.size()) {
		RCHARINFO* pCharInfo = m_CharInfoMap.begin()->second;
		delete pCharInfo;
		m_CharInfoMap.erase(m_CharInfoMap.begin());
	}
}

bool RFont::m_bInFont = false;

bool RFont::BeginFont()
{
	if (m_bInFont) return true;

	auto pDevice = RGetDevice();

	pDevice->SetRenderState(D3DRS_ZENABLE,    FALSE);
	pDevice->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
	pDevice->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
	pDevice->SetRenderState(D3DRS_SRCBLEND,   D3DBLEND_SRCALPHA);
	pDevice->SetRenderState(D3DRS_DESTBLEND,  D3DBLEND_INVSRCALPHA);
	pDevice->SetRenderState(D3DRS_ALPHATESTENABLE,  FALSE);
	pDevice->SetRenderState(D3DRS_ALPHAREF,         0x08);
	pDevice->SetRenderState(D3DRS_ALPHAFUNC,  D3DCMP_GREATEREQUAL);

	constexpr bool bFiltering = true;

	if (bFiltering) {
		pDevice->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
		pDevice->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
	} else {
		pDevice->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
		pDevice->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
	}

	pDevice->SetRenderState(D3DRS_LIGHTING,   FALSE);
	pDevice->SetRenderState(D3DRS_SPECULARENABLE,   FALSE);
	pDevice->SetRenderState(D3DRS_FILLMODE,   D3DFILL_SOLID);
	pDevice->SetRenderState(D3DRS_CULLMODE,   D3DCULL_NONE);
	pDevice->SetRenderState(D3DRS_STENCILENABLE,    FALSE);
	pDevice->SetRenderState(D3DRS_CLIPPING,         TRUE);
	pDevice->SetRenderState(D3DRS_CLIPPLANEENABLE,  FALSE);
	pDevice->SetRenderState(D3DRS_VERTEXBLEND,      FALSE);
	pDevice->SetRenderState(D3DRS_INDEXEDVERTEXBLENDENABLE, FALSE);
	pDevice->SetRenderState(D3DRS_FOGENABLE,        FALSE);

	pDevice->SetTextureStageState(0, D3DTSS_COLOROP,   D3DTOP_MODULATE);
	pDevice->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
	pDevice->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);

	pDevice->SetTextureStageState(0, D3DTSS_ALPHAOP,   D3DTOP_MODULATE);
	pDevice->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
	pDevice->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);

	pDevice->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);

	pDevice->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0);
	pDevice->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	pDevice->SetTextureStageState(1, D3DTSS_COLOROP,   D3DTOP_DISABLE);
	pDevice->SetTextureStageState(1, D3DTSS_ALPHAOP,   D3DTOP_DISABLE);

	RGetDevice()->SetFVF(D3DFVF_FONT2DVERTEX);
	RGetDevice()->SetTexture(0, g_FontTexture.GetTexture());

	g_nFontCount = 0;

	m_bInFont = true;

	return true;
}

bool RFont::EndFont()
{
	if (!m_bInFont) return true;

#ifdef __EMSCRIPTEN__
	// Flush shadow buffer to GPU before drawing
	if (s_fontTextureDirty && g_FontTexture.GetTexture()) {
		D3DLOCKED_RECT d3dlr;
		if (g_FontTexture.GetTexture()->LockRect(0, &d3dlr, NULL, NULL) == D3D_OK) {
			memcpy(d3dlr.pBits, s_fontTextureData, sizeof(s_fontTextureData));
			g_FontTexture.GetTexture()->UnlockRect(0);
		}
		s_fontTextureDirty = false;
		// Re-bind the texture since UnlockRect may invalidate the binding
		RGetDevice()->SetTexture(0, g_FontTexture.GetTexture());
	}
#endif

	if (g_nFontCount) {
#ifdef __EMSCRIPTEN__
		// Use DrawPrimitiveUP on WASM: it has proper XYZRHW handling
		// (viewport override, depth test disable, scissor setup) that
		// DrawIndexedPrimitiveUP lacks for pre-transformed 2D vertices.
		static FONT2DVERTEX expanded[6 * MAX_FONT_BUFFER];
		for (int i = 0; i < g_nFontCount; i++) {
			for (int j = 0; j < 6; j++) {
				expanded[i * 6 + j] = g_FontVertexBuffer[g_FontIndexBuffer[i * 6 + j]];
			}
		}
		auto hr = RGetDevice()->DrawPrimitiveUP(D3DPT_TRIANGLELIST, g_nFontCount * 2,
			expanded, sizeof(FONT2DVERTEX));
#else
		auto hr = RGetDevice()->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, g_nFontCount * 4, g_nFontCount * 2,
			g_FontIndexBuffer, D3DFMT_INDEX16, g_FontVertexBuffer, sizeof(FONT2DVERTEX));
#endif

		ASSERT(hr == D3D_OK);

		g_nFontCount = 0;
	}

	RGetDevice()->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
	RGetDevice()->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);

	m_bInFont = false;
	return true;
}

static const char* inc(const char* c) {
#ifdef __EMSCRIPTEN__
	// UTF-8 aware character increment
	unsigned char ch = (unsigned char)*c;
	if (ch < 0x80) return c + 1;
	if ((ch & 0xE0) == 0xC0) return c + 2;
	if ((ch & 0xF0) == 0xE0) return c + 3;
	if ((ch & 0xF8) == 0xF0) return c + 4;
	return c + 1;
#else
	return (const char*)_mbsinc((const unsigned char*)c);
#endif
}

static const wchar_t* inc(const wchar_t* c) {
	return c + 1;
}

static size_t len(const char* str) {
	return strlen(str);
}

static size_t len(const wchar_t* str) {
	return wcslen(str);
}

template <typename CharT>
void RFont::DrawTextImpl(float x, float y, const BasicStringView<CharT>& Text,
	u32 dwColor, float fScale)
{
	if (Text.empty())
		return;

	bool bPrevInFont = false;

	BeginFont();

	auto p = Text.data();
	CharT szChar[4];

	while (true)
	{
		auto pp = inc(p);
		if (pp - p == 1) {
			szChar[0] = *p;
			szChar[1] = 0;
		}
		else {
			szChar[0] = *p;
			szChar[1] = *(p + 1);
			szChar[2] = 0;
		}
		_ASSERT(pp - p == 2 || pp - p == 1);

		WORD key = *(WORD*)szChar;

		auto i = m_CharInfoMap.find(key);

		RCHARINFO *pInfo = NULL;
		if (i == m_CharInfoMap.end()) {
			pInfo = new RCHARINFO;
			bool bRet = m_pFontTexture->MakeFontBitmap(m_hFont, pInfo, szChar,
				m_nOutlineStyle, m_ColorArg1, m_ColorArg2);
			if (bRet)
				m_CharInfoMap.insert(RCHARINFOMAP::value_type(key, pInfo));
			else {
				SAFE_DELETE(pInfo);
			}
		}
		else
		{
			pInfo = i->second;
			if (m_pFontTexture->IsNeedUpdate(pInfo->nFontTextureIndex, pInfo->nFontTextureID)) {
				m_pFontTexture->MakeFontBitmap(m_hFont, pInfo, szChar,
					m_nOutlineStyle, m_ColorArg1, m_ColorArg2);
			}
		}

		if (pInfo != NULL) {
			static FONT2DVERTEX vertices[RFONT_VERTEXCOUNT];
			u16 indices[6] = { 3, 0, 2, 0, 1, 2 };

			int nWidth = min(RFONT_CELL_SIZE, pInfo->nWidth);
			int w = int(nWidth * fScale);
			int h = int(RFONT_CELL_SIZE * fScale);

			if (x + w > RGetViewport()->X && x < RGetViewport()->X + RGetViewport()->Width &&
				y + h > RGetViewport()->Y && y < RGetViewport()->Y + RGetViewport()->Height)
			{
				vertices[0].pos = { x, y, 0, 1 };
				vertices[1].pos = { x, y + h, 0, 1 };
				vertices[2].pos = { x + w, y + h, 0, 1 };
				vertices[3].pos = { x + w, y, 0, 1 };

				int nCellX = pInfo->nFontTextureIndex % m_pFontTexture->GetCellCountX();
				int nCellY = pInfo->nFontTextureIndex / m_pFontTexture->GetCellCountX();

				float fMinX = (float)(.5f + nCellX * RFONT_CELL_SIZE) / (float)m_pFontTexture->GetWidth();
				float fMaxX = (float)(.5f + nCellX * RFONT_CELL_SIZE + nWidth) / (float)m_pFontTexture->GetWidth();
				float fMinY = (float)(.5f + nCellY * RFONT_CELL_SIZE) / (float)m_pFontTexture->GetHeight();
				float fMaxY = (float)(.5f + (nCellY + 1) * RFONT_CELL_SIZE) / (float)m_pFontTexture->GetHeight();

				vertices[0].tu = fMinX; vertices[0].tv = fMinY;
				vertices[1].tu = fMinX; vertices[1].tv = fMaxY;
				vertices[2].tu = fMaxX; vertices[2].tv = fMaxY;
				vertices[3].tu = fMaxX; vertices[3].tv = fMinY;

				vertices[0].color = vertices[1].color = vertices[2].color = vertices[3].color = dwColor;

				for (int i = 0; i < 6; i++) {
					indices[i] += g_nFontCount * 4;
				}

				memcpy(g_FontVertexBuffer + g_nFontCount * 4, vertices, sizeof(vertices));
				memcpy(g_FontIndexBuffer + g_nFontCount * 6, indices, sizeof(indices));
				g_nFontCount++;
			}

			if (m_nOutlineStyle == 1)
				x += min(int(pInfo->nWidth * fScale + 1), RFONT_CELL_SIZE);
			else
				x += (pInfo->nWidth * fScale);
		}

		p = pp;

		if (p - Text.data() >= int(Text.size()))
			break;
	}

	if (!bPrevInFont)
		EndFont();
}

void RFont::DrawText(float x, float y, const StringView& Text, u32 Color, float Scale) {
	return DrawTextImpl(x, y, Text, Color, Scale);
}
void RFont::DrawText(float x, float y, const WStringView& Text, u32 Color, float Scale) {
	return DrawTextImpl(x, y, Text, Color, Scale);
}

template <typename CharT>
int RFont::GetTextWidthImpl(const CharT* szText, int nSize)
{
	if (!nSize || !szText || !szText[0]) return 0;
	if (nSize == -1) nSize = len(szText);

	int nWidth = 0;

	auto p = szText;
	CharT szChar[4];

	while (true)
	{
		auto pp = inc(p);

		if (pp - p == 1) {
			szChar[0] = *p;
			szChar[1] = 0;
		}
		else {
			szChar[0] = *p;
			szChar[1] = *(p + 1);
			szChar[2] = 0;
		}
		_ASSERT(pp - p == 2 || pp - p == 1);

		WORD key = *(WORD*)szChar;

		auto i = m_CharInfoMap.find(key);

		RCHARINFO *pInfo = NULL;

		int nCurWidth;
		if (i == m_CharInfoMap.end()) {
			nCurWidth = m_pFontTexture->GetCharWidth(m_hFont, szChar);
			pInfo = new RCHARINFO;
			pInfo->nWidth = nCurWidth;
			pInfo->nFontTextureIndex = -1;
			m_CharInfoMap.emplace(key, pInfo);
		}
		else
		{
			nCurWidth = (*i->second).nWidth;
		}

		nWidth += nCurWidth;

		p = pp;

		if (p - szText >= nSize)
			break;
	}

	return nWidth;
}

int RFont::GetTextWidth(const char* szText, int nSize)
{
	return GetTextWidthImpl(szText, nSize);
}

int RFont::GetTextWidth(const wchar_t* szText, int nSize)
{
	return GetTextWidthImpl(szText, nSize);
}

_NAMESPACE_REALSPACE2_END
