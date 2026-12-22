// Crisp two-tone rail symbols in device pixels. Accent follows the active
// tab and hover colours supplied by the existing button painter.
void paintRailIcon(HDC dc,int id,int x,int y,COLORREF color){
    const int saved=SaveDC(dc);
    SetViewportOrgEx(dc,x-12,y-10,nullptr);
    const bool selected=color==stackAccent,hot=color==stackListText;
    const COLORREF trim=selected?RGB(255,230,173):hot?RGB(209,246,239):RGB(156,184,201);
    const COLORREF accent=selected?stackAccent:hot?stackListText:RGB(103,212,192);
    const COLORREF shade=selected?RGB(57,41,23):RGB(12,24,32);
    auto box=[&](int left,int top,int right,int bottom,COLORREF ink){
        stackFill(dc,{left,top,right,bottom},ink);
    };
    auto line=[&](int ax,int ay,int bx,int by){
        MoveToEx(dc,ax,ay,nullptr);LineTo(dc,bx,by);
    };
    auto pen=CreatePen(PS_SOLID,2,trim);
    SelectObject(dc,pen);SelectObject(dc,GetStockObject(HOLLOW_BRUSH));
    switch(id){
    case FoldMedia:{
        box(1,2,23,19,trim);box(2,3,22,18,shade);
        for(int i=3;i<21;i+=5){
            box(i,4,i+3,6,trim);box(i,15,i+3,17,trim);
        }
        for(int i=0;i<6;++i)box(10+i,7+i/2,11+i,14-i/2,accent);
        break;}
    case FoldEq:
        for(int i=0;i<3;++i){
            const int column=4+8*i;
            const int level=i==0?6:i==1?14:9;
            box(column-1,2,column+2,19,shade);
            box(column,2,column+1,19,trim);
            box(column-3,level-2,column+4,level+3,shade);
            box(column-3,level-2,column+4,level+2,i==1?accent:trim);
            box(column-2,level,column+3,level+1,shade);
        }
        break;
    case FoldMonitor:{
        box(1,2,23,16,trim);box(2,3,22,15,shade);
        box(10,16,14,18,trim);box(7,18,17,19,trim);
        int heights[]={3,6,4,9,7,5};
        for(int i=0;i<6;++i)box(3+i*3,14-heights[i],5+i*3,14,accent);
        break;}
    case FoldReplay:
        Arc(dc,4,2,22,19,3,11,5,6);
        line(4,2,4,8);line(4,8,10,8);
        box(12,6,14,11,accent);box(12,10,17,12,accent);
        break;
    case FoldKeys:
        box(0,3,24,18,trim);box(1,4,23,17,shade);
        for(int row:{6,10})for(int col=3;col<21;col+=4)box(col,row,col+2,row+2,trim);
        box(7,14,17,16,accent);
        break;
    case FoldQuick:
        for(int left:{3,14})for(int top:{2,12}){
            bool marked=left==14&&top==2;
            box(left,top,left+7,top+7,marked?accent:trim);
            if(!marked)box(left+2,top+2,left+5,top+5,shade);
        }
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
