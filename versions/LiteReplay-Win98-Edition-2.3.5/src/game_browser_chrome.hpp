// Native dialog controls retain keyboard navigation and accessibility names.
namespace browserChrome {
constexpr std::array<int,7> tools{10,11,12,13,17,18,19};

inline int units(HWND h,int x){
    RECT r{0,0,x,0};MapDialogRect(h,&r);return int(r.right);
}

inline HIMAGELIST toolbarImages(HWND h){
    // Request the common controls' standard 16-pixel command strip.
    HWND provider=CreateWindowExW(0,TOOLBARCLASSNAMEW,nullptr,WS_CHILD|CCS_NORESIZE,
        0,0,0,0,h,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!provider)return nullptr;
    SendMessageW(provider,TB_BUTTONSTRUCTSIZE,sizeof(TBBUTTON),0);
    SendMessageW(provider,TB_LOADIMAGES,IDB_STD_SMALL_COLOR,(LPARAM)HINST_COMMCTRL);
    auto strip=reinterpret_cast<HIMAGELIST>(SendMessageW(provider,TB_GETIMAGELIST,0,0));
    // The provider owns its strip and lives for the lifetime of this dialog.
    return strip;
}

inline void initialize(HWND h){
    if(auto strip=toolbarImages(h))SetPropW(h,L"lrCommandStrip",strip);
    lr_ui::caption(h);
    ListView_SetBkColor(GetDlgItem(h,15),RGB(255,255,255));
    ListView_SetTextBkColor(GetDlgItem(h,15),CLR_NONE);
    const auto iconSize=GetSystemMetrics(SM_CYSMICON);
    SendDlgItemMessageW(h,14,LB_SETITEMHEIGHT,0,std::max(iconSize+6,units(h,13)));
}

inline void drawTool(const DRAWITEMSTRUCT& item){
    auto h=GetParent(item.hwndItem);
    auto r=item.rcItem;
    const bool pressed=item.itemState&ODS_SELECTED;
    auto dc=item.hDC;
    FillRect(dc,&r,lr_ui::paintBrushes().surface);
    lr_ui::bevel(dc,r,pressed);
    if(pressed)OffsetRect(&r,1,1);
    wchar_t caption[64]{};GetWindowTextW(item.hwndItem,caption,64);
    auto font=(HFONT)SendMessageW(item.hwndItem,WM_GETFONT,0,0);
    auto old=SelectObject(dc,font?font:GetStockObject(DEFAULT_GUI_FONT));
    SIZE extent{};GetTextExtentPoint32W(dc,caption,lstrlenW(caption),&extent);
    int left=r.left+std::max<LONG>(4,(r.right-r.left-21-extent.cx)/2);
    int top=(r.top+r.bottom-16)/2;
    int standard=-1,icon=0;
    switch(item.CtlID){
    case 10:standard=STD_FILENEW;break;
    case 11:standard=STD_PROPERTIES;break;
    case 13:standard=STD_FIND;break;
    case 17:icon=7;break;
    case 18:icon=6;break;
    case 19:icon=3;break;
    }
    auto strip=(HIMAGELIST)GetPropW(h,L"lrCommandStrip");
    if(item.CtlID==12){
        POINT arrow[]={{left+3,top+1},{left+14,top+8},{left+3,top+15}};
        auto brush=CreateSolidBrush(RGB(0,108,84));
        auto before=SelectObject(dc,brush);Polygon(dc,arrow,3);SelectObject(dc,before);DeleteObject(brush);
    }else if(standard<0||!strip||!ImageList_Draw(strip,standard,dc,left,top,ILD_TRANSPARENT))
        RetroDesktop::pixelIcon(dc,icon,left,top,1);
    r.left=left+21;
    lr_ui::label(dc,item.hwndItem,r,RGB(22,24,26),caption,DT_LEFT|DT_NOPREFIX);
    SelectObject(dc,old);
    if(item.itemState&ODS_FOCUS){r=item.rcItem;InflateRect(&r,-4,-4);DrawFocusRect(dc,&r);}
}

inline void category(const DRAWITEMSTRUCT& item){
    if(item.itemID==UINT(-1))return;
    auto list=item.hwndItem;auto dc=item.hDC;auto r=item.rcItem;
    bool selected=item.itemState&ODS_SELECTED;
    lr_ui::fill(dc,r,selected?RGB(13,45,103):RGB(255,255,255));
    int x=r.left+(item.itemID<2?5:17);
    RetroDesktop::pixelIcon(dc,item.itemID==0?0:item.itemID==1?7:3,x,(r.top+r.bottom-16)/2,1);
    auto length=SendMessageW(list,LB_GETTEXTLEN,item.itemID,0);
    if(length>=0){
        std::wstring title(size_t(length)+1,L'\0');
        SendMessageW(list,LB_GETTEXT,item.itemID,(LPARAM)title.data());
        r.left=x+21;
        lr_ui::label(dc,list,r,selected?RGB(255,255,255):RGB(30,30,30),title.c_str(),DT_LEFT|DT_NOPREFIX);
    }
    if(item.itemState&ODS_FOCUS){r=item.rcItem;InflateRect(&r,-1,-1);DrawFocusRect(dc,&r);}
}

inline void layout(HWND h){
    RECT client{};GetClientRect(h,&client);
    int width=int(client.right),height=int(client.bottom);
    if(width<120||height<100)return;
    const int margin=5,gap=3;
    int buttonWidth=std::max(units(h,50),84),buttonHeight=std::max(units(h,15),26);
    int available=width-2*margin;
    int perLine=std::clamp((available+gap)/(buttonWidth+gap),1,int(tools.size()));
    for(int i=0;i<int(tools.size());++i){
        MoveWindow(GetDlgItem(h,tools[i]),margin+(i%perLine)*(buttonWidth+gap),
            margin+(i/perLine)*(buttonHeight+gap),buttonWidth,buttonHeight,TRUE);
    }
    int pathY=margin+((int(tools.size())+perLine-1)/perLine)*(buttonHeight+gap)+3;
    int lineHeight=std::max(units(h,13),22),addressWidth=std::max(units(h,26),42);
    MoveWindow(GetDlgItem(h,24),margin,pathY,addressWidth,lineHeight,TRUE);
    MoveWindow(GetDlgItem(h,25),margin+addressWidth+gap,pathY,available-addressWidth-gap,lineHeight,TRUE);
    int contentY=pathY+lineHeight+margin,statusY=height-margin-lineHeight;
    int side=std::clamp(width/4,units(h,64),units(h,125));
    int contentHeight=std::max(20,statusY-margin-contentY);
    MoveWindow(GetDlgItem(h,14),margin,contentY,side,contentHeight,TRUE);
    MoveWindow(GetDlgItem(h,15),margin+side+gap,contentY,available-side-gap,contentHeight,TRUE);
    MoveWindow(GetDlgItem(h,26),margin,statusY,side,lineHeight,TRUE);
    MoveWindow(GetDlgItem(h,16),margin+side+gap,statusY,available-side-gap,lineHeight,TRUE);
}
}

