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

void paintEmptyPlayer(HDC dc,RECT area){
    if(area.bottom<170||area.right<220)return;
    for(int x:{18,int(area.right)-18})for(int y:{17,int(area.bottom)-17}){
        int dx=x<area.right/2?1:-1,dy=y<area.bottom/2?1:-1;
        for(int k=0;k<12;++k){
            stackFill(dc,{x+k*dx,y,x+k*dx+1,y+1},stackTrim);
            stackFill(dc,{x,y+k*dy,x+1,y+k*dy+1},stackTrim);
        }
    }
}
