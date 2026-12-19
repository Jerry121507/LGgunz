#include "stdafx.h"
#include "ZConfiguration.h"
#include "RealSpace2.h"
#include "Mint.h"
#include "Mint4R2.h"
#include "ZActionDef.h"
#include "ZHelpScreen.h"
#include "ZInput.h"
#include "VertexTypes.h"

_USING_NAMESPACE_REALSPACE2

#define NUM_BAR_BITMAP	1
#define IL_TEXT_BUFFER_SIZE 512
#define ADJUST_SIZE				0.5f
#define ADJUST_SIZE2			0.0f
#define FADEIN_NUM_DRAWING		120
#define FADEOUT_NUM_DRAWING		120
#define BLENDING_NUM_DRAWING	240

extern MDrawContextR2* g_pDC;

void TextOutKeymap(int skey,int x,int y)
{
	static char szTemp[256] = "";

	ZCONFIG_KEYBOARD* pKey = ZGetConfiguration()->GetKeyboard();
	int nScanCode = pKey->ActionKeys[ skey ].nVirtualKey;

	char pStr[128];
	ZGetInput()->GetInputKeyName(nScanCode,pStr,sizeof(pStr));
	int nLen = (int)strlen(pStr);
	if(nLen>5)
	{
		pStr[4]='.';
		pStr[5]='.';
		pStr[6]=0;
		nLen = 5;
	}
	if(nLen) { nLen/=2;	}

	sprintf_safe(szTemp,"%s",pStr);
	g_pDC->Text( x-nLen*7, y, szTemp);
}

ZHelpScreen::ZHelpScreen()
{
	m_bDrawHelpScreen = false;
	m_pHelpScreenBitmap = NULL;
}

ZHelpScreen::~ZHelpScreen()
{
	if(m_pHelpScreenBitmap) {
		delete m_pHelpScreenBitmap;
		m_pHelpScreenBitmap = NULL;
	}
}

void ZHelpScreen::ChangeMode() {

	m_bDrawHelpScreen = !m_bDrawHelpScreen;

	if(m_bDrawHelpScreen) {
		m_pHelpScreenBitmap = new MBitmapR2;
		m_pHelpScreenBitmap->Create("HelpScreen",RGetDevice(), "Interface/default/help/key.png" );
	}
	else {
		if(m_pHelpScreenBitmap) {
			delete m_pHelpScreenBitmap;
			m_pHelpScreenBitmap = NULL;
		}
	}
}

void ZHelpScreen::DrawHelpScreen()
{
	if( !m_bDrawHelpScreen )
		return;

	if(m_pHelpScreenBitmap==NULL) 
		return;

	if(m_pHelpScreenBitmap->m_pTexture==NULL)
		return;

	const float scale = min(RGetScreenWidth() / 800.0f, RGetScreenHeight() / 600.0f);
	float mx = (RGetScreenWidth() - 800.0f * scale) * 0.5f;
	float my = (RGetScreenHeight() - 600.0f * scale) * 0.5f;
	float mw = 800.0f * scale;
	float mh = 600.0f * scale;

	float msx = 0.f;
	float msy = 0.f;
	float msw = 800.f;
	float msh = 600.f;

	float ftw = 800.f;//(float)m_pHelpScreenBitmap->m_pTexture->GetWidth();
	float fth = 600.f;//(float)m_pHelpScreenBitmap->m_pTexture->GetHeight();
	float msw2 = msw; 
	float msh2 = msh;

	D3DFORMAT d3dformat = m_pHelpScreenBitmap->m_pTexture->GetFormat();

	if( d3dformat==D3DFMT_DXT1 ||
		d3dformat==D3DFMT_DXT2 ||
		d3dformat==D3DFMT_DXT3 ||
		d3dformat==D3DFMT_DXT4 ||
		d3dformat==D3DFMT_DXT5 )
	{
		msw2 = (float)NextPowerOfTwo((int)msw);
		msh2 = (float)NextPowerOfTwo((int)msh);
	}

	RGetDevice()->SetRenderState( D3DRS_LIGHTING, FALSE);

	ScreenSpaceTexVertex Sprite[4] =
	{
		{mx      - ADJUST_SIZE , my      - ADJUST_SIZE , 0, 1.0f, (msx)/ftw       , (msy)/fth },
		{mx + mw - ADJUST_SIZE2, my      - ADJUST_SIZE , 0, 1.0f, (msx + msw2)/ftw, (msy)/fth },
		{mx + mw - ADJUST_SIZE2, my + mh - ADJUST_SIZE2, 0, 1.0f, (msx + msw2)/ftw, (msy + msh2)/fth },
		{mx      - ADJUST_SIZE , my + mh - ADJUST_SIZE2, 0, 1.0f, (msx)/ftw       , (msy + msh2)/fth},
	};

	RGetDevice()->SetRenderState( D3DRS_ALPHABLENDENABLE, TRUE );
	RGetDevice()->SetRenderState( D3DRS_SRCBLEND,D3DBLEND_SRCALPHA );	
	RGetDevice()->SetRenderState( D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA );
	RGetDevice()->SetTextureStageState( 0, D3DTSS_COLORARG1 , D3DTA_TEXTURE );
	RGetDevice()->SetTextureStageState( 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1 );
	RGetDevice()->SetTextureStageState( 0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE );
	RGetDevice()->SetTextureStageState( 0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1 );

	RGetDevice()->SetFVF(ScreenSpaceTexFVF);
	RGetDevice()->SetTexture( 0, m_pHelpScreenBitmap->m_pTexture->GetTexture() );
	RGetDevice()->SetSamplerState( 0, D3DSAMP_MAGFILTER , D3DTEXF_POINT );
	RGetDevice()->SetSamplerState( 0, D3DSAMP_MINFILTER , D3DTEXF_POINT );

	RGetDevice()->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, 2, Sprite, sizeof(ScreenSpaceTexVertex));

	RGetDevice()->SetSamplerState( 0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR );
	RGetDevice()->SetSamplerState( 0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR );

	g_pDC->SetColor(MCOLOR(0xFF000000));

	g_pDC->SetFont(MFontManager::Get("FONTb11b"));

	// Font scaling is handled by MFontR2::m_bScaleByResolution now; transform
	// only the authored 800x600 keymap coordinates with the same scale as the image.
	auto X = [mx, scale](float x) { return (int)(mx + x * scale); };
	auto Y = [my, scale](float y) { return (int)(my + y * scale); };

	TextOutKeymap(ZACTION_MELEE_WEAPON, X(90), Y(193));
	TextOutKeymap(ZACTION_PRIMARY_WEAPON, X(148), Y(193));
	TextOutKeymap(ZACTION_SECONDARY_WEAPON, X(209), Y(193));
	TextOutKeymap(ZACTION_ITEM1, X(265), Y(193));
	TextOutKeymap(ZACTION_ITEM2, X(323), Y(193));

	TextOutKeymap(ZACTION_PREV_WEAPON, X(105), Y(258));
	TextOutKeymap(ZACTION_FORWARD, X(162), Y(258));
	TextOutKeymap(ZACTION_NEXT_WEAPON, X(222), Y(258));
	TextOutKeymap(ZACTION_RELOAD, X(280), Y(258));

	TextOutKeymap(ZACTION_LEFT, X(120), Y(323));
	TextOutKeymap(ZACTION_BACK, X(178), Y(323));
	TextOutKeymap(ZACTION_RIGHT, X(239), Y(323));

	TextOutKeymap(ZACTION_JUMP, X(196), Y(390));
}
