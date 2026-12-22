constexpr int StackStats=2220,StackHardware=2221,StackHardwareText=2222;
bool stackShowStats=true,stackStatsWasVisible=false;
RECT stackSidebar{},stackStatsArea{};
std::array<int,3> stackStatsPercent{-1,-1,-1};

bool compactStatsVisible(){return foldPage==FoldPage::Monitor&&stackShowStats&&compactShellVisible();}

void refreshCompactStats(const PerformanceSnapshot& sample){
    const auto percent=[](double value){return value<0?-1:int(std::clamp(value,0.0,100.0)+0.5);};
    const std::array<int,3> next{percent(sample.systemCpu),percent(sample.systemGpu),
        sample.ramValid&&sample.totalRam?percent(100.0*sample.usedRam/sample.totalRam):-1};
    if(next==stackStatsPercent)return;
    stackStatsPercent=next;
    InvalidateRect(compactWindow,&stackStatsArea,FALSE);
}

std::wstring stackMemorySize(uint64_t bytes){
    wchar_t text[40]{};
    swprintf_s(text,L"%.1f GiB",double(bytes)/(1024.0*1024.0*1024.0));
    return text;
}

struct StackComputerInfo {
    std::wstring cpu;
    DWORD threads=0;
    uint64_t memory=0;
    std::vector<std::pair<std::wstring,uint64_t>> adapters;
};

StackComputerInfo readStackComputer(){
    StackComputerInfo info;
    wchar_t processor[256]{};
    DWORD bytes=sizeof(processor);
    if(RegGetValueW(HKEY_LOCAL_MACHINE,L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
        L"ProcessorNameString",RRF_RT_REG_SZ,nullptr,processor,&bytes)==ERROR_SUCCESS)info.cpu=processor;
    info.threads=GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    MEMORYSTATUSEX memory{sizeof(memory)};
    if(GlobalMemoryStatusEx(&memory))info.memory=memory.ullTotalPhys;
    ComPtr<IDXGIFactory1> factory;
    if(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))){
        for(UINT index=0;;++index){
            ComPtr<IDXGIAdapter1> adapter;
            if(FAILED(factory->EnumAdapters1(index,&adapter)))break;
            DXGI_ADAPTER_DESC1 details{};
            if(SUCCEEDED(adapter->GetDesc1(&details))&&!(details.Flags&DXGI_ADAPTER_FLAG_SOFTWARE))
                info.adapters.emplace_back(details.Description,details.DedicatedVideoMemory);
        }
    }
    return info;
}

void showStackComputer(){
    static const auto info=readStackComputer();
    const auto unavailable=compactLabel(L"不可用",L"Unavailable");
    auto text=L"CPU  "+(info.cpu.empty()?std::wstring(unavailable):info.cpu);
    if(info.threads)text+=L"  /  "+std::to_wstring(info.threads)+compactLabel(L" 线程",L" threads");
    text+=L"\r\n"+std::wstring(compactLabel(L"内存  ",L"RAM  "))+(info.memory?stackMemorySize(info.memory):unavailable);
    if(info.adapters.empty())text+=L"\r\nGPU  "+std::wstring(unavailable);
    for(size_t index=0;index<info.adapters.size();++index){
        const auto& [name,memory]=info.adapters[index];
        text+=L"\r\nGPU";
        if(info.adapters.size()>1)text+=L" "+std::to_wstring(index+1);
        text+=L"  "+name;
        if(memory)text+=L"  /  "+stackMemorySize(memory)+compactLabel(L" 专用",L" dedicated");
    }
    stackTextAt(StackHardwareText,text.c_str());
}

void selectStackSidebar(bool monitor){
    if(stackShowStats==monitor)return;
    stackShowStats=monitor;
    if(monitor)stackStatsPercent.fill(-1);
    else showStackComputer();
    ShowWindow(stackItem(StackHardwareText),monitor?SW_HIDE:SW_SHOWNA);
    for(int id:{StackStats,StackHardware})InvalidateRect(stackItem(id),nullptr,FALSE);
    InvalidateRect(compactWindow,&stackStatsArea,FALSE);
    refresh();
}

void paintStackSidebar(HDC dc){
    if(stackSidebar.right<=stackSidebar.left)return;
    chromeBevel(dc,stackSidebar,stackFace,stackTrim,chromeEdge);
    if(!stackShowStats)return;
    chromeBevel(dc,stackStatsArea,stackReadout,chromeEdge,stackTrim);
    const wchar_t* labels[]={L"CPU",L"GPU",compactLabel(L"内存",L"RAM")};
    const COLORREF colors[]={stackAccent,RGB(121,188,179),RGB(159,155,218)};
    const int row=(stackStatsArea.bottom-stackStatsArea.top-8)/3;
    SetTextColor(dc,stackText);
    SetBkMode(dc,TRANSPARENT);
    for(int i=0;i<3;++i){
        const int top=stackStatsArea.top+4+i*row;
        RECT label{stackStatsArea.left+9,top,stackStatsArea.left+55,top+row};
        RECT value{stackStatsArea.right-61,top,stackStatsArea.right-8,top+row};
        DrawTextW(dc,labels[i],-1,&label,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
        const int usage=stackStatsPercent[size_t(i)];
        const auto caption=usage<0?std::wstring(L"—"):std::to_wstring(usage)+L"%";
        DrawTextW(dc,caption.c_str(),-1,&value,DT_RIGHT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
        const int y=top+row/2;
        const RECT bar{label.right,y-3,value.left-5,y+4};
        for(int segment=0;segment<25;++segment){
            const int start=bar.left+(bar.right-bar.left)*segment/25;
            const int end=bar.left+(bar.right-bar.left)*(segment+1)/25;
            const COLORREF ink=segment>=22?RGB(247,126,101):colors[i];
            stackFill(dc,{start,bar.top-1,end-2,bar.bottom+1},usage>segment*4?ink:RGB(37,52,65));
        }
    }
}
