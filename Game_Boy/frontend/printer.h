#pragma once
#include <cstring>

static std::vector<uint32_t> lastPrint;
static std::vector<uint32_t> testStrip;
static bool testingPrinter = false;
static bool previewing = false;
static unsigned seenPrints = 0;

static void clearPrints() {
    lastPrint.clear();
    testingPrinter = false;
    previewing = false;
    seenPrints = 0;
}

static bool writeBitmap(const fs::path& path, const uint32_t* pixels, int height) {
    BITMAPFILEHEADER header{};
    BITMAPINFOHEADER info{};
    info.biSize = sizeof(info);
    info.biWidth = 160;
    info.biHeight = -height;
    info.biPlanes = 1;
    info.biBitCount = 32;
    info.biSizeImage = static_cast<DWORD>(160*height*4);
    header.bfType = 0x4D42;
    header.bfOffBits = sizeof(header) + sizeof(info);
    header.bfSize = header.bfOffBits + info.biSizeImage;
    std::vector<uint8_t> bytes(header.bfSize);
    std::memcpy(bytes.data(), &header, sizeof(header));
    std::memcpy(bytes.data()+sizeof(header), &info, sizeof(info));
    std::memcpy(bytes.data()+header.bfOffBits, pixels, info.biSizeImage);
    return writeAtomic(path,bytes);
}

static void exportPrint(HWND window, const std::vector<uint32_t>& image) {
    wchar_t name[1024] = L"Game Boy Print.bmp";
    OPENFILENAMEW file{};
    file.lStructSize = sizeof(file);
    file.hwndOwner = window;
    file.lpstrFilter = L"Bitmap image\0*.bmp\0";
    file.lpstrFile = name;
    file.nMaxFile = 1024;
    file.lpstrDefExt = L"bmp";
    file.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&file)) return;
    if (!writeBitmap(name,image.data(),static_cast<int>(image.size()/160)))
        MessageBoxW(window,L"Could not save this print.",L"Game Boy Printer",MB_OK|MB_ICONERROR);
    else slotStatus = "Print saved";
}

static void printerMenu(HWND window) {
    output->clear();
    releaseButtons();
    auto& printer = displayMemory->printer;
    auto menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING | (partner ? MF_GRAYED : 0), 1,
                printer ? L"Disconnect printer" : L"Connect printer");
    AppendMenuW(menu, MF_STRING, 2, L"Preview test strip");
    AppendMenuW(menu, MF_STRING | (lastPrint.empty() ? MF_GRAYED : 0), 3, L"Preview last print");
    const bool test = previewing && testingPrinter;
    AppendMenuW(menu, MF_STRING | (!test && lastPrint.empty() ? MF_GRAYED : 0), 4,
                test ? L"Save test strip as bitmap…" : L"Save last print as bitmap…");
    if (previewing) AppendMenuW(menu, MF_STRING, 6, L"Return to game");
    int choice = popup(window,menu);
    if (choice == 1 && !partner) {
        if (displayMemory->serialPort().internal()) {
            MessageBoxW(window,L"Wait for the serial transfer to finish.",L"Game Boy Printer",MB_OK);
            return;
        }
        if (printer) printer.reset();
        else printer.emplace();
        seenPrints = 0;
        slotStatus = printer ? "Printer connected" : "Printer disconnected";
        previewing = false;
    } else if (choice == 2) {
        testStrip = Printer::selfTest().pixels();
        testingPrinter = true;
        previewing = !testStrip.empty();
        if (!previewing) slotStatus = "Print test failed";
    } else if (choice == 3) {
        testingPrinter = false;
        previewing = !lastPrint.empty();
    } else if (choice == 4 && (test || !lastPrint.empty())) exportPrint(window,test ? testStrip : lastPrint);
    else if (choice == 6) previewing = false;
}

static void showPrint(HDC dc, RECT area) {
    const auto& image = testingPrinter ? testStrip : lastPrint;
    const int height = static_cast<int>(image.size()/160);
    const double scale = std::min((area.right-36.0)/160, (area.bottom-150.0)/height);
    const int w = static_cast<int>(scale*160), h = static_cast<int>(scale*height);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = 160;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    centeredText(dc,area.right,26,testingPrinter ? "Game Boy Printer   /   Test strip" : "Game Boy Printer   /   Preview");
    SetStretchBltMode(dc,COLORONCOLOR);
    StretchDIBits(dc,(area.right-w)/2,(area.bottom-h)/2,w,h,0,0,160,height,
                  image.data(),&info,DIB_RGB_COLORS,SRCCOPY);
    centeredText(dc,area.right,area.bottom-48,"F9 printer menu     Esc return to game");
}
