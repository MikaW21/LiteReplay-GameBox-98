// Keep the native static's text for screen readers. Paint a seven-segment display over it.
LRESULT CALLBACK digitalReadout(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR){
    if(msg==WM_SETTEXT){
        LRESULT result=DefSubclassProc(h,msg,w,l);InvalidateRect(h,nullptr,FALSE);return result;
    }
    if(msg==WM_ERASEBKGND)return TRUE;
    if(msg!=WM_PAINT&&msg!=WM_PRINTCLIENT)return DefSubclassProc(h,msg,w,l);
    PAINTSTRUCT ps{};HDC dc=msg==WM_PAINT?BeginPaint(h,&ps):reinterpret_cast<HDC>(w);
    RECT r{};GetClientRect(h,&r);
    wchar_t text[80]{};GetWindowTextW(h,text,80);
    int saved=SaveDC(dc);
    chromeBevel(dc,r,RGB(6,13,20),chromeEdge,stackTrim);
    // Inset smoked glass. The highlight ends before the lit segments.
    stackFill(dc,{1,1,r.right-1,2},RGB(18,30,39));
    stackFill(dc,{2,2,r.right-2,3},RGB(29,44,55));
    stackFill(dc,{2,3,r.right-2,4},RGB(17,28,38));
    stackFill(dc,{2,r.bottom-3,r.right-2,r.bottom-2},RGB(17,30,39));
    const int y=(r.bottom-16)/2;
    auto advance=[](wchar_t c){return c==L'.'||c==L':'?4:c==L' '?3:c==L'/'?9:10;};
    int width=0;for(auto c:text)if(c)width+=advance(c);
    int x=(r.right-width)/2;
    COLORREF ink=stackAccent,glint=RGB(255,223,156),idle=RGB(40,34,26);
    constexpr unsigned masks[]={63,6,91,79,102,109,125,7,127,111};
    if(x<2){
        SelectObject(dc,compactDigital);SetTextColor(dc,ink);SetBkMode(dc,TRANSPARENT);
        DrawTextW(dc,text,-1,&r,DT_SINGLELINE|DT_VCENTER|DT_CENTER);
    }else for(auto c:text){
        if(!c)break;
        if(c>=L'0'&&c<=L'9'){
            RECT segments[]={{1,0,7,2},{6,2,8,7},{6,9,8,14},{1,14,7,16},{0,9,2,14},{0,2,2,7},{1,7,7,9}};
            for(int i=0;i<7;++i){
                OffsetRect(&segments[i],x,y);
                const bool lit=(masks[c-L'0']&(1u<<i))!=0;
                stackFill(dc,segments[i],lit?ink:idle);
                if(lit&&(i==0||i==3||i==6)){
                    RECT edge=segments[i];edge.bottom=edge.top+1;
                    stackFill(dc,edge,glint);
                }
            }
        }else if(c==L'/'){
            for(int i=0;i<14;++i)stackFill(dc,{x+6-i/3,y+i+1,x+7-i/3,y+i+2},RGB(89,112,124));
            ink=RGB(149,190,207);glint=RGB(187,216,225);idle=RGB(21,36,44);
        }else if(c==L':'){
            for(int i:{4,11})stackFill(dc,{x,y+i,x+2,y+i+2},ink);
        }else if(c==L'.')stackFill(dc,{x,y+14,x+2,y+16},ink);
        x+=advance(c);
    }
    RestoreDC(dc,saved);
    if(msg==WM_PAINT)EndPaint(h,&ps);
    return 0;
}