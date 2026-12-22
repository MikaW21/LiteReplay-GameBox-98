// Draw each symbol on a 24 by 20 grid so the rail works without an icon font.
void paintRailIcon(HDC dc,int id,int x,int y,COLORREF color){
    const int saved=SaveDC(dc);
    SetViewportOrgEx(dc,x-12,y-10,nullptr);
    auto pen=CreatePen(PS_SOLID,2,color);
    SelectObject(dc,pen);
    SelectObject(dc,GetStockObject(HOLLOW_BRUSH));
    auto line=[&](int ax,int ay,int bx,int by){
        MoveToEx(dc,ax,ay,nullptr);LineTo(dc,bx,by);
    };
    switch(id){
    case FoldMedia:
        Rectangle(dc,2,3,22,18);
        line(9,7,15,10);line(15,10,9,14);line(9,14,9,7);
        break;
    case FoldEq:
        for(int i=0;i<3;++i){
            const int column=4+8*i;
            const int level=i==0?6:i==1?14:9;
            line(column,2,column,19);
            stackFill(dc,{column-3,level-2,column+4,level+2},color);
        }
        break;
    case FoldMonitor:
        line(1,11,6,11);line(6,11,10,3);line(10,3,14,17);
        line(14,17,18,9);line(18,9,24,9);
        break;
    case FoldReplay:
        Arc(dc,4,2,21,19,3,11,5,6);
        line(4,2,4,8);line(4,8,10,8);
        line(12,6,12,11);line(12,11,16,13);
        break;
    case FoldKeys:
        Rectangle(dc,1,3,23,18);
        for(int row:{7,10})for(int col=5;col<21;col+=4)
            stackFill(dc,{col,row,col+2,row+2},color);
        line(8,14,17,14);
        break;
    case FoldQuick:
        for(int left:{3,14})for(int top:{2,13})Rectangle(dc,left,top,left+7,top+6);
        break;
    }
    RestoreDC(dc,saved);DeleteObject(pen);
}

void paintEmptyPlayer(HDC dc,RECT area,bool hot){
    const int x=area.right/2,y=area.bottom/2;
    const auto accent=hot?stackAccent:stackListText;
    const int size=area.bottom<160?17:25;
    const int cy=y-14;
    const int saved=SaveDC(dc);
    if(area.bottom>=170&&area.right>=220){
        for(int cx:{18,int(area.right)-18})for(int ty:{17,int(area.bottom)-17}){
            int dx=cx<x?1:-1,dy=ty<y?1:-1;
            for(int k=0;k<12;++k){
                stackFill(dc,{cx+k*dx,ty,cx+k*dx+1,ty+1},stackTrim);
                stackFill(dc,{cx,ty+k*dy,cx+1,ty+k*dy+1},stackTrim);
            }
        }
        for(int side:{-1,1})for(int n=0;n<9;++n){
            int left=x+side*(size+19+n*6)-1;
            int level=1+(8-n)*(n%3+1)/2;
            stackFill(dc,{left,cy-level,left+3,cy+level},n<3?accent:stackTrim);
        }
        RECT brand{0,cy-size-35,area.right,cy-size-11};
        SelectObject(dc,compactDigital);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(145,174,192));
        DrawTextW(dc,L"L I T E R E P L A Y",-1,&brand,DT_SINGLELINE|DT_CENTER|DT_VCENTER);
    }
    auto pen=CreatePen(PS_SOLID,2,accent);
    SelectObject(dc,pen);
    SelectObject(dc,GetStockObject(HOLLOW_BRUSH));
    Ellipse(dc,x-size,cy-size,x+size+1,cy+size+1);
    SelectObject(dc,GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc,accent);
    POINT triangle[]={{x-5,cy-8},{x+8,cy},{x-5,cy+8}};
    Polygon(dc,triangle,3);
    SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,stackText);
    area.top=cy+size+10;
    DrawTextW(dc,compactLabel(L"点击打开视频",L"Click to open a video"),-1,&area,
        DT_SINGLELINE|DT_CENTER|DT_TOP|DT_NOPREFIX);
    RestoreDC(dc,saved);DeleteObject(pen);
}
