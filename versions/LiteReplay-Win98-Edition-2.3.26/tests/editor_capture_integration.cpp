// Windows integration smoke. Arguments: bundled editor-tools, a playable sample (2+ seconds), fresh output directory.
#include <windows.h>
#include <tlhelp32.h>
#include <future>
#include <iostream>
#include "editor_panel.hpp"

namespace ed = lr_editor;
namespace fs = std::filesystem;

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void pumpUntil(const std::function<bool()>& done, const char* label) {
    const auto deadline = GetTickCount64() + 15000;
    while (!done()) {
        require(GetTickCount64() < deadline, label);
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            // Complete workers in the test loop so failures can be reported without a modal dialog.
            if (msg.hwnd == ed::mainWindow && msg.message == WM_TIMER) continue;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (ed::busy) {
            std::lock_guard<std::mutex> lock(ed::resultMutex);
            if (ed::resultReady && !ed::workResult.error.empty())
                throw std::runtime_error(ed::workResult.error);
        }
        ed::tick();
        Sleep(10);
    }
}

DWORD ffmpegPriority() {
    lc::Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    PROCESSENTRY32W entry{sizeof entry};
    if (Process32FirstW(snapshot.h, &entry)) do {
        if (entry.th32ParentProcessID == GetCurrentProcessId() && !_wcsicmp(entry.szExeFile, L"ffmpeg.exe")) {
            lc::Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID));
            if (process.h) return GetPriorityClass(process.h);
        }
    } while (Process32NextW(snapshot.h, &entry));
    return 0;
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 4) return 2;
    int outcome = 1;
    const auto tools = fs::absolute(argv[1]);
    const auto sample = fs::absolute(argv[2]);
    const auto output = fs::absolute(argv[3]);
    fs::create_directories(output);
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 2;
    INITCOMMONCONTROLSEX controls{sizeof controls, ICC_WIN95_CLASSES | ICC_BAR_CLASSES};
    InitCommonControlsEx(&controls);
    HWND parent = CreateWindowW(L"STATIC", L"Editor capture test", WS_OVERLAPPEDWINDOW,
                                0, 0, 1120, 800, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    std::vector<std::wstring> saved;
    try {
        require(parent != nullptr, "Create test window");
        ed::initialize(parent, output, tools, true, [&](const std::wstring& path) { saved.push_back(path); });
        ed::setCaptureActive(true);
        ed::importVideos({sample});
        pumpUntil([] { return !ed::busy; }, "Import while recording");
        require(ed::current == 0 && ed::sourceReady(), "Import or metadata missing");
        SendMessageW(ed::mainWindow,WM_COMMAND,MAKEWPARAM(25,BN_CLICKED),LPARAM(ed::ui[25]));
        pumpUntil([] { return ed::previewReady && ed::previewTime > 0.08; }, "MFPlay did not advance during recording");
        ed::setCaptureActive(false);
        ed::setCaptureActive(true);
        require(ed::player && ed::playingClip == 0 && !ed::cancel, "Starting capture stopped preview");
        ed::previewTime = 0.4;
        ed::seekPreview();
        pumpUntil([] {
            PROPVARIANT position{};
            MFP_MEDIAPLAYER_STATE state{};
            const bool reached = SUCCEEDED(ed::player->GetState(&state)) && state == MFP_MEDIAPLAYER_STATE_PAUSED &&
                SUCCEEDED(ed::player->GetPosition(MFP_POSITIONTYPE_100NS, &position)) && position.vt == VT_I8 &&
                std::abs(ed::activeRange.sourceTime(position.hVal.QuadPart) - 0.4) < .06;
            PropVariantClear(&position);
            return reached;
        }, "Seek during recording");
        ed::stopPreview();
        ed::selectClip(0);
        SendMessageW(ed::mainWindow,WM_COMMAND,MAKEWPARAM(100,BN_CLICKED),LPARAM(ed::ui[100]));
        pumpUntil([] { return ed::previewReady && ed::previewTime > 0.08; }, "Sequence preview did not advance");
        ed::stopPreview();
        SetWindowTextW(ed::ui[30], L"0.25");
        SetWindowTextW(ed::ui[31], L"1.25");
        ed::applyTrim();
        require(ed::project.clips[0].in == .25 && ed::project.clips[0].out == 1.25, "Trim during recording");
        ed::project.settings.encoder = 1;
        ed::rebuild();
        const auto regular = output / L"encoded.mp4";
        const auto fast = output / L"copy.mp4";
        ed::setCaptureActive(false);
        ed::startEncodedExport(regular);
        ed::setCaptureActive(true);
        require(ed::busy && !ed::cancel, "Starting capture canceled export");
        pumpUntil([] { return !ed::busy; }, "Capture during CPU export");
        ed::startCopyExport(ed::project.clips.front(), fast);
        pumpUntil([] { return !ed::busy; }, "Stream copy during capture");
        require(saved == std::vector<std::wstring>{regular.wstring(), fast.wstring()}, "Successful export callbacks");
        std::atomic<bool> cancel{false};
        for (auto path : {regular, fast}) {
            auto media = lc::run(tools / L"ffprobe.exe", {"-v", "error", "-show_entries", "stream=codec_type", lc::utf8(path.wstring())}, cancel);
            require(!media.code && media.output.find("codec_type=video") != std::string::npos, "Export has no video");
        }
        ed::setCaptureActive(false);
        lc::processPriority = BELOW_NORMAL_PRIORITY_CLASS;
        auto running = std::async(std::launch::async, [&] {
            return lc::run(tools / L"ffmpeg.exe", {"-v", "error", "-re", "-i", lc::utf8(sample.wstring()),
                           "-t", "2", "-c", "copy", "-f", "mp4", lc::utf8((output/L"paced.mp4").wstring())}, cancel);
        });
        pumpUntil([] { return ffmpegPriority() == BELOW_NORMAL_PRIORITY_CLASS; }, "Configured export priority");
        ed::setCaptureActive(true);
        pumpUntil([] { return ffmpegPriority() == IDLE_PRIORITY_CLASS; }, "Running child priority during capture");
        ed::setCaptureActive(false);
        pumpUntil([] { return ffmpegPriority() == BELOW_NORMAL_PRIORITY_CLASS; }, "Running child priority after capture");
        require(!running.get().code, "Paced export did not finish");
        std::cout << "PASS: import, MFPlay playback/seek, trim, encoded export, stream copy, callbacks and live child priority.\n";
        outcome = 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << "\nEditor status: " << lc::utf8(ed::value(80)) << '\n';
    }
    ed::shutdown();
    DestroyWindow(parent);
    CoUninitialize();
    return outcome;
}

