#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>

#define APP_NAME "TinyPaint"

#define TOOLBAR_WIDTH 72
#define STATUSBAR_HEIGHT 42
#define TOOL_BUTTON_HEIGHT 34
#define COLOR_CELL_SIZE 20
#define COLOR_CELL_GAP 4

#define IDM_NEW 100
#define IDM_SAVEAS 101
#define IDM_EXIT 102
#define IDM_ABOUT 103

enum ToolId {
    TOOL_PEN = 0,
    TOOL_BRUSH = 1,
    TOOL_ERASER = 2,
    TOOL_FILL = 3,
    TOOL_COUNT = 4
};

typedef struct ToolButton {
    const char *label;
    int id;
    int size;
} ToolButton;

static const ToolButton g_tools[TOOL_COUNT] = {
    { "Pen", TOOL_PEN, 1 },
    { "Brush", TOOL_BRUSH, 4 },
    { "Erase", TOOL_ERASER, 10 },
    { "Fill", TOOL_FILL, 0 }
};

static const COLORREF g_palette[] = {
    RGB(0, 0, 0),
    RGB(128, 128, 128),
    RGB(128, 0, 0),
    RGB(255, 0, 0),
    RGB(128, 128, 0),
    RGB(255, 255, 0),
    RGB(0, 128, 0),
    RGB(0, 255, 0),
    RGB(0, 128, 128),
    RGB(0, 255, 255),
    RGB(0, 0, 128),
    RGB(0, 0, 255),
    RGB(128, 0, 128),
    RGB(255, 0, 255),
    RGB(255, 255, 255),
    RGB(255, 192, 128)
};

static HINSTANCE g_instance;
static DWORD *g_canvasPixels;
static BITMAPINFO g_canvasInfo;
static int g_canvasWidth;
static int g_canvasHeight;
static int g_activeTool = TOOL_PEN;
static COLORREF g_activeColor = RGB(0, 0, 0);
static BOOL g_drawing;
static POINT g_lastPoint;

static int MinInt(int a, int b) {
    return a < b ? a : b;
}

static int MaxInt(int a, int b) {
    return a > b ? a : b;
}

static int AbsInt(int value) {
    return value < 0 ? -value : value;
}

static int ClampInt(int value, int minValue, int maxValue) {
    if (value < minValue) {
        return minValue;
    }
    if (value > maxValue) {
        return maxValue;
    }
    return value;
}

static RECT GetToolbarRect(const RECT *clientRect) {
    RECT rect;
    rect.left = 0;
    rect.top = 0;
    rect.right = TOOLBAR_WIDTH;
    rect.bottom = clientRect->bottom - STATUSBAR_HEIGHT;
    if (rect.bottom < rect.top) {
        rect.bottom = rect.top;
    }
    return rect;
}

static RECT GetStatusRect(const RECT *clientRect) {
    RECT rect;
    rect.left = 0;
    rect.top = clientRect->bottom - STATUSBAR_HEIGHT;
    rect.right = clientRect->right;
    rect.bottom = clientRect->bottom;
    if (rect.top < 0) {
        rect.top = 0;
    }
    return rect;
}

static RECT GetCanvasRect(const RECT *clientRect) {
    RECT rect;
    rect.left = TOOLBAR_WIDTH + 4;
    rect.top = 4;
    rect.right = clientRect->right - 4;
    rect.bottom = clientRect->bottom - STATUSBAR_HEIGHT - 4;
    if (rect.right < rect.left) {
        rect.right = rect.left;
    }
    if (rect.bottom < rect.top) {
        rect.bottom = rect.top;
    }
    return rect;
}

static RECT GetToolRect(int index, const RECT *clientRect) {
    RECT toolbarRect = GetToolbarRect(clientRect);
    RECT rect;
    rect.left = toolbarRect.left + 10;
    rect.right = toolbarRect.right - 10;
    rect.top = toolbarRect.top + 10 + index * (TOOL_BUTTON_HEIGHT + 6);
    rect.bottom = rect.top + TOOL_BUTTON_HEIGHT;
    return rect;
}

static RECT GetClearRect(const RECT *clientRect) {
    RECT toolbarRect = GetToolbarRect(clientRect);
    RECT rect;
    rect.left = toolbarRect.left + 10;
    rect.right = toolbarRect.right - 10;
    rect.bottom = toolbarRect.bottom - 10;
    rect.top = rect.bottom - TOOL_BUTTON_HEIGHT;
    if (rect.top < rect.left) {
        rect.top = rect.left;
    }
    return rect;
}

static RECT GetColorRect(int index, const RECT *clientRect) {
    RECT statusRect = GetStatusRect(clientRect);
    int row = index / 8;
    int column = index % 8;
    RECT rect;
    rect.left = 12 + column * (COLOR_CELL_SIZE + COLOR_CELL_GAP);
    rect.top = statusRect.top + 8 + row * (COLOR_CELL_SIZE + COLOR_CELL_GAP);
    rect.right = rect.left + COLOR_CELL_SIZE;
    rect.bottom = rect.top + COLOR_CELL_SIZE;
    return rect;
}

static void FillSolid(HDC hdc, const RECT *rect, COLORREF color) {
    HBRUSH brush = CreateSolidBrush(color);
    if (brush != 0) {
        FillRect(hdc, rect, brush);
        DeleteObject(brush);
    }
}

static void FrameInset(HDC hdc, const RECT *rect, BOOL raised) {
    DrawEdge(hdc, (RECT *)rect, raised ? EDGE_RAISED : EDGE_SUNKEN, BF_RECT | BF_ADJUST);
}

static void DrawPanelText(HDC hdc, const RECT *rect, const char *text, UINT format) {
    HFONT font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    HFONT oldFont = (HFONT)SelectObject(hdc, font);
    SetBkMode(hdc, TRANSPARENT);
    DrawTextA(hdc, text, -1, (RECT *)rect, format);
    SelectObject(hdc, oldFont);
}

static BOOL WriteAll(HANDLE fileHandle, const void *buffer, DWORD byteCount) {
    const BYTE *cursor = (const BYTE *)buffer;

    while (byteCount > 0) {
        DWORD bytesWritten = 0;
        if (!WriteFile(fileHandle, cursor, byteCount, &bytesWritten, 0) || bytesWritten == 0) {
            return FALSE;
        }
        cursor += bytesWritten;
        byteCount -= bytesWritten;
    }

    return TRUE;
}

static BOOL SaveCanvasToFile(const char *filePath) {
    BITMAPFILEHEADER fileHeader;
    BITMAPINFOHEADER infoHeader;
    HANDLE fileHandle;
    DWORD pixelDataSize;
    int y;
    BOOL ok = FALSE;

    if (g_canvasPixels == 0 || g_canvasWidth <= 0 || g_canvasHeight <= 0) {
        return FALSE;
    }

    pixelDataSize = (DWORD)((SIZE_T)g_canvasWidth * (SIZE_T)g_canvasHeight * sizeof(DWORD));

    ZeroMemory(&fileHeader, sizeof(fileHeader));
    fileHeader.bfType = 0x4D42;
    fileHeader.bfOffBits = sizeof(fileHeader) + sizeof(infoHeader);
    fileHeader.bfSize = fileHeader.bfOffBits + pixelDataSize;

    ZeroMemory(&infoHeader, sizeof(infoHeader));
    infoHeader.biSize = sizeof(infoHeader);
    infoHeader.biWidth = g_canvasWidth;
    infoHeader.biHeight = g_canvasHeight;
    infoHeader.biPlanes = 1;
    infoHeader.biBitCount = 32;
    infoHeader.biCompression = BI_RGB;
    infoHeader.biSizeImage = pixelDataSize;

    fileHandle = CreateFileA(
        filePath,
        GENERIC_WRITE,
        0,
        0,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        0
    );
    if (fileHandle == INVALID_HANDLE_VALUE) {
        return FALSE;
    }

    if (!WriteAll(fileHandle, &fileHeader, sizeof(fileHeader))) {
        goto cleanup;
    }
    if (!WriteAll(fileHandle, &infoHeader, sizeof(infoHeader))) {
        goto cleanup;
    }

    for (y = g_canvasHeight - 1; y >= 0; --y) {
        const DWORD *row = g_canvasPixels + (SIZE_T)y * (SIZE_T)g_canvasWidth;
        if (!WriteAll(fileHandle, row, (DWORD)((SIZE_T)g_canvasWidth * sizeof(DWORD)))) {
            goto cleanup;
        }
    }

    ok = TRUE;

cleanup:
    CloseHandle(fileHandle);
    return ok;
}

static void SaveCanvasWithDialog(HWND hwnd) {
    OPENFILENAMEA openFileName;
    char filePath[MAX_PATH];

    ZeroMemory(&filePath, sizeof(filePath));
    lstrcpyA(filePath, "TinyPaint.bmp");

    ZeroMemory(&openFileName, sizeof(openFileName));
    openFileName.lStructSize = sizeof(openFileName);
    openFileName.hwndOwner = hwnd;
    openFileName.lpstrFilter = "Bitmap Files (*.bmp)\0*.bmp\0All Files (*.*)\0*.*\0\0";
    openFileName.lpstrFile = filePath;
    openFileName.nMaxFile = MAX_PATH;
    openFileName.lpstrDefExt = "bmp";
    openFileName.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;

    if (!GetSaveFileNameA(&openFileName)) {
        return;
    }

    if (!SaveCanvasToFile(filePath)) {
        MessageBoxA(hwnd, "Could not save the bitmap file.", APP_NAME, MB_OK | MB_ICONERROR);
    }
}

static void ClearCanvasSurface(void) {
    int x;
    int y;

    if (g_canvasPixels == 0) {
        return;
    }

    for (y = 0; y < g_canvasHeight; ++y) {
        for (x = 0; x < g_canvasWidth; ++x) {
            g_canvasPixels[y * g_canvasWidth + x] = RGB(255, 255, 255);
        }
    }
}

static BOOL ResizeCanvas(int width, int height) {
    DWORD *newPixels;
    DWORD *oldPixels = g_canvasPixels;
    int oldWidth = g_canvasWidth;
    int oldHeight = g_canvasHeight;
    int x;
    int y;

    if (width <= 0 || height <= 0) {
        return FALSE;
    }
    if (width == g_canvasWidth && height == g_canvasHeight && g_canvasPixels != 0) {
        return TRUE;
    }

    newPixels = (DWORD *)HeapAlloc(GetProcessHeap(), 0, (SIZE_T)width * (SIZE_T)height * sizeof(DWORD));
    if (newPixels == 0) {
        return FALSE;
    }

    for (y = 0; y < height; ++y) {
        for (x = 0; x < width; ++x) {
            newPixels[y * width + x] = RGB(255, 255, 255);
        }
    }

    if (oldPixels != 0) {
        int copyWidth = MinInt(width, oldWidth);
        int copyHeight = MinInt(height, oldHeight);
        for (y = 0; y < copyHeight; ++y) {
            for (x = 0; x < copyWidth; ++x) {
                newPixels[y * width + x] = oldPixels[y * oldWidth + x];
            }
        }
    }

    if (oldPixels != 0) {
        HeapFree(GetProcessHeap(), 0, oldPixels);
    }

    ZeroMemory(&g_canvasInfo, sizeof(g_canvasInfo));
    g_canvasInfo.bmiHeader.biSize = sizeof(g_canvasInfo.bmiHeader);
    g_canvasInfo.bmiHeader.biWidth = width;
    g_canvasInfo.bmiHeader.biHeight = -height;
    g_canvasInfo.bmiHeader.biPlanes = 1;
    g_canvasInfo.bmiHeader.biBitCount = 32;
    g_canvasInfo.bmiHeader.biCompression = BI_RGB;

    g_canvasPixels = newPixels;
    g_canvasWidth = width;
    g_canvasHeight = height;
    return TRUE;
}

static void DestroyCanvas(void) {
    if (g_canvasPixels != 0) {
        HeapFree(GetProcessHeap(), 0, g_canvasPixels);
        g_canvasPixels = 0;
    }
    ZeroMemory(&g_canvasInfo, sizeof(g_canvasInfo));
    g_canvasWidth = 0;
    g_canvasHeight = 0;
}

static BOOL WindowPointToCanvas(HWND hwnd, int x, int y, POINT *point) {
    RECT clientRect;
    RECT canvasRect;

    GetClientRect(hwnd, &clientRect);
    canvasRect = GetCanvasRect(&clientRect);

    if (x < canvasRect.left || x >= canvasRect.right || y < canvasRect.top || y >= canvasRect.bottom) {
        return FALSE;
    }

    point->x = ClampInt(x - canvasRect.left, 0, g_canvasWidth - 1);
    point->y = ClampInt(y - canvasRect.top, 0, g_canvasHeight - 1);
    return TRUE;
}

static COLORREF ActiveStrokeColor(void) {
    if (g_activeTool == TOOL_ERASER) {
        return RGB(255, 255, 255);
    }
    return g_activeColor;
}

static int ActiveStrokeSize(void) {
    return g_tools[g_activeTool].size;
}

static const char *ActiveToolLabel(void) {
    switch (g_activeTool) {
    case TOOL_ERASER:
        return "Tool: Erase";
    case TOOL_FILL:
        return "Tool: Fill";
    default:
        return "Tool: Draw";
    }
}

static BOOL FloodFillCanvas(int startX, int startY, COLORREF color) {
    COLORREF targetColor;
    POINT *stack;
    SIZE_T stackCapacity;
    SIZE_T stackSize;
    BOOL ok = FALSE;

    if (g_canvasPixels == 0) {
        return FALSE;
    }
    if (startX < 0 || startX >= g_canvasWidth || startY < 0 || startY >= g_canvasHeight) {
        return FALSE;
    }

    targetColor = g_canvasPixels[startY * g_canvasWidth + startX];
    if (targetColor == color) {
        return TRUE;
    }

    stackCapacity = (SIZE_T)g_canvasWidth * (SIZE_T)g_canvasHeight;
    stack = (POINT *)HeapAlloc(GetProcessHeap(), 0, stackCapacity * sizeof(POINT));
    if (stack == 0) {
        return FALSE;
    }

    stack[0].x = startX;
    stack[0].y = startY;
    stackSize = 1;

    while (stackSize > 0) {
        POINT point = stack[--stackSize];
        int left = point.x;
        int right = point.x;
        int x;

        if (g_canvasPixels[point.y * g_canvasWidth + point.x] != targetColor) {
            continue;
        }

        while (left > 0 && g_canvasPixels[point.y * g_canvasWidth + (left - 1)] == targetColor) {
            --left;
        }
        while (right + 1 < g_canvasWidth && g_canvasPixels[point.y * g_canvasWidth + (right + 1)] == targetColor) {
            ++right;
        }

        for (x = left; x <= right; ++x) {
            g_canvasPixels[point.y * g_canvasWidth + x] = color;
        }

        if (point.y > 0) {
            BOOL inSpan = FALSE;
            for (x = left; x <= right; ++x) {
                if (g_canvasPixels[(point.y - 1) * g_canvasWidth + x] == targetColor) {
                    if (!inSpan) {
                        stack[stackSize].x = x;
                        stack[stackSize].y = point.y - 1;
                        ++stackSize;
                        inSpan = TRUE;
                    }
                } else {
                    inSpan = FALSE;
                }
            }
        }

        if (point.y + 1 < g_canvasHeight) {
            BOOL inSpan = FALSE;
            for (x = left; x <= right; ++x) {
                if (g_canvasPixels[(point.y + 1) * g_canvasWidth + x] == targetColor) {
                    if (!inSpan) {
                        stack[stackSize].x = x;
                        stack[stackSize].y = point.y + 1;
                        ++stackSize;
                        inSpan = TRUE;
                    }
                } else {
                    inSpan = FALSE;
                }
            }
        }
    }

    ok = TRUE;
    HeapFree(GetProcessHeap(), 0, stack);
    return ok;
}

static void DrawBrushStamp(int centerX, int centerY, int radius, COLORREF color) {
    int x;
    int y;
    int radiusSquared = radius * radius;

    if (g_canvasPixels == 0) {
        return;
    }

    for (y = -radius; y <= radius; ++y) {
        for (x = -radius; x <= radius; ++x) {
            int drawX = centerX + x;
            int drawY = centerY + y;
            if (x * x + y * y > radiusSquared) {
                continue;
            }
            if (drawX < 0 || drawX >= g_canvasWidth || drawY < 0 || drawY >= g_canvasHeight) {
                continue;
            }
            g_canvasPixels[drawY * g_canvasWidth + drawX] = color;
        }
    }
}

static void DrawStroke(POINT from, POINT to) {
    int x0 = from.x;
    int y0 = from.y;
    int x1 = to.x;
    int y1 = to.y;
    int dx = AbsInt(x1 - x0);
    int sx = x0 < x1 ? 1 : -1;
    int dy = -AbsInt(y1 - y0);
    int sy = y0 < y1 ? 1 : -1;
    int error = dx + dy;
    COLORREF color = ActiveStrokeColor();
    int radius = ActiveStrokeSize();

    if (g_canvasPixels == 0) {
        return;
    }

    for (;;) {
        int twiceError;
        DrawBrushStamp(x0, y0, radius, color);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        twiceError = error * 2;
        if (twiceError >= dy) {
            error += dy;
            x0 += sx;
        }
        if (twiceError <= dx) {
            error += dx;
            y0 += sy;
        }
    }
}

static void DrawToolButton(HDC hdc, const RECT *rect, const char *label, BOOL pressed) {
    RECT inner = *rect;
    FillRect(hdc, rect, (HBRUSH)GetStockObject(LTGRAY_BRUSH));
    DrawEdge(hdc, &inner, pressed ? EDGE_SUNKEN : EDGE_RAISED, BF_RECT | BF_ADJUST);
    DrawPanelText(hdc, &inner, label, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void DrawPalette(HDC hdc, const RECT *clientRect) {
    int index;
    RECT previewRect;
    RECT labelRect;

    for (index = 0; index < (int)(sizeof(g_palette) / sizeof(g_palette[0])); ++index) {
        RECT rect = GetColorRect(index, clientRect);
        FillSolid(hdc, &rect, g_palette[index]);
        FrameRect(hdc, &rect, (HBRUSH)GetStockObject(BLACK_BRUSH));
        if (g_palette[index] == g_activeColor) {
            InflateRect(&rect, 2, 2);
            DrawEdge(hdc, &rect, EDGE_SUNKEN, BF_RECT);
        }
    }

    previewRect.left = 220;
    previewRect.top = clientRect->bottom - STATUSBAR_HEIGHT + 8;
    previewRect.right = previewRect.left + 34;
    previewRect.bottom = previewRect.top + 34;
    FillSolid(hdc, &previewRect, g_activeColor);
    DrawEdge(hdc, &previewRect, EDGE_SUNKEN, BF_RECT);

    labelRect.left = previewRect.right + 10;
    labelRect.top = previewRect.top;
    labelRect.right = clientRect->right - 8;
    labelRect.bottom = previewRect.bottom;
    DrawPanelText(hdc, &labelRect, ActiveToolLabel(), DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

static void RenderWindow(HWND hwnd, HDC hdc) {
    RECT clientRect;
    RECT toolbarRect;
    RECT statusRect;
    RECT canvasRect;
    int index;

    GetClientRect(hwnd, &clientRect);
    toolbarRect = GetToolbarRect(&clientRect);
    statusRect = GetStatusRect(&clientRect);
    canvasRect = GetCanvasRect(&clientRect);

    FillRect(hdc, &clientRect, (HBRUSH)(COLOR_BTNFACE + 1));
    FillRect(hdc, &toolbarRect, (HBRUSH)(COLOR_BTNFACE + 1));
    FillRect(hdc, &statusRect, (HBRUSH)(COLOR_BTNFACE + 1));

    DrawEdge(hdc, &toolbarRect, EDGE_RAISED, BF_RECT);
    DrawEdge(hdc, &statusRect, EDGE_RAISED, BF_RECT);
    DrawEdge(hdc, &canvasRect, EDGE_SUNKEN, BF_RECT);

    for (index = 0; index < TOOL_COUNT; ++index) {
        RECT rect = GetToolRect(index, &clientRect);
        DrawToolButton(hdc, &rect, g_tools[index].label, g_activeTool == g_tools[index].id);
    }

    {
        RECT clearRect = GetClearRect(&clientRect);
        DrawToolButton(hdc, &clearRect, "Clear", FALSE);
    }

    if (g_canvasPixels != 0 && g_canvasWidth > 0 && g_canvasHeight > 0) {
        StretchDIBits(
            hdc,
            canvasRect.left,
            canvasRect.top,
            g_canvasWidth,
            g_canvasHeight,
            0,
            0,
            g_canvasWidth,
            g_canvasHeight,
            g_canvasPixels,
            &g_canvasInfo,
            DIB_RGB_COLORS,
            SRCCOPY
        );
        FrameRect(hdc, &canvasRect, (HBRUSH)GetStockObject(BLACK_BRUSH));
    }

    DrawPalette(hdc, &clientRect);
}

static void PaintWindow(HWND hwnd, HDC hdc, const RECT *paintRect) {
    RECT clientRect;
    HDC memoryDC;
    HBITMAP bufferBitmap;
    HBITMAP oldBitmap;

    GetClientRect(hwnd, &clientRect);

    memoryDC = CreateCompatibleDC(hdc);
    if (memoryDC == 0) {
        RenderWindow(hwnd, hdc);
        return;
    }

    bufferBitmap = CreateCompatibleBitmap(hdc, clientRect.right, clientRect.bottom);
    if (bufferBitmap == 0) {
        DeleteDC(memoryDC);
        RenderWindow(hwnd, hdc);
        return;
    }

    oldBitmap = (HBITMAP)SelectObject(memoryDC, bufferBitmap);
    RenderWindow(hwnd, memoryDC);

    BitBlt(
        hdc,
        paintRect->left,
        paintRect->top,
        paintRect->right - paintRect->left,
        paintRect->bottom - paintRect->top,
        memoryDC,
        paintRect->left,
        paintRect->top,
        SRCCOPY
    );

    SelectObject(memoryDC, oldBitmap);
    DeleteObject(bufferBitmap);
    DeleteDC(memoryDC);
}

static void InvalidateCanvas(HWND hwnd) {
    RECT clientRect;
    RECT canvasRect;

    GetClientRect(hwnd, &clientRect);
    canvasRect = GetCanvasRect(&clientRect);
    InvalidateRect(hwnd, &canvasRect, FALSE);
}

static void ResetDrawingState(HWND hwnd) {
    if (g_drawing) {
        g_drawing = FALSE;
        ReleaseCapture();
        InvalidateCanvas(hwnd);
    }
}

static void HandlePanelClick(HWND hwnd, int x, int y) {
    RECT clientRect;
    POINT hitPoint;
    int index;

    GetClientRect(hwnd, &clientRect);
    hitPoint.x = x;
    hitPoint.y = y;

    for (index = 0; index < TOOL_COUNT; ++index) {
        RECT rect = GetToolRect(index, &clientRect);
        if (PtInRect(&rect, hitPoint)) {
            g_activeTool = g_tools[index].id;
            InvalidateRect(hwnd, &rect, FALSE);
            InvalidateRect(hwnd, 0, FALSE);
            return;
        }
    }

    {
        RECT clearRect = GetClearRect(&clientRect);
        if (PtInRect(&clearRect, hitPoint)) {
            ClearCanvasSurface();
            InvalidateCanvas(hwnd);
            return;
        }
    }

    for (index = 0; index < (int)(sizeof(g_palette) / sizeof(g_palette[0])); ++index) {
        RECT rect = GetColorRect(index, &clientRect);
        if (PtInRect(&rect, hitPoint)) {
            g_activeColor = g_palette[index];
            InvalidateRect(hwnd, 0, FALSE);
            return;
        }
    }
}

static void BeginDraw(HWND hwnd, int x, int y) {
    POINT point;
    if (WindowPointToCanvas(hwnd, x, y, &point)) {
        if (g_activeTool == TOOL_FILL) {
            if (FloodFillCanvas(point.x, point.y, g_activeColor)) {
                InvalidateCanvas(hwnd);
            }
            return;
        }
        g_drawing = TRUE;
        g_lastPoint = point;
        SetCapture(hwnd);
        DrawStroke(point, point);
        InvalidateCanvas(hwnd);
    }
}

static void ContinueDraw(HWND hwnd, int x, int y) {
    POINT point;
    if (!g_drawing) {
        return;
    }

    if (WindowPointToCanvas(hwnd, x, y, &point)) {
        DrawStroke(g_lastPoint, point);
        g_lastPoint = point;
        InvalidateCanvas(hwnd);
    }
}

static void EndDraw(HWND hwnd) {
    ResetDrawingState(hwnd);
}

static void ShowAbout(HWND hwnd) {
    MessageBoxA(
        hwnd,
        "TinyPaint\n\nA minimal Win32 paint toy built with User32 and GDI.",
        APP_NAME,
        MB_OK | MB_ICONINFORMATION
    );
}

static LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_CREATE:
        return 0;

    case WM_SIZE:
        {
            RECT clientRect;
            RECT canvasRect;
            GetClientRect(hwnd, &clientRect);
            canvasRect = GetCanvasRect(&clientRect);
            ResizeCanvas(MaxInt(1, canvasRect.right - canvasRect.left), MaxInt(1, canvasRect.bottom - canvasRect.top));
        }
        InvalidateRect(hwnd, 0, TRUE);
        return 0;

    case WM_LBUTTONDOWN:
        {
            int x = GET_X_LPARAM(lParam);
            int y = GET_Y_LPARAM(lParam);
            POINT point;
            if (WindowPointToCanvas(hwnd, x, y, &point)) {
                BeginDraw(hwnd, x, y);
            } else {
                HandlePanelClick(hwnd, x, y);
            }
        }
        return 0;

    case WM_MOUSEMOVE:
        if ((wParam & MK_LBUTTON) != 0) {
            ContinueDraw(hwnd, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        }
        return 0;

    case WM_LBUTTONUP:
        EndDraw(hwnd);
        return 0;

    case WM_CAPTURECHANGED:
        g_drawing = FALSE;
        return 0;

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case IDM_NEW:
            ClearCanvasSurface();
            InvalidateCanvas(hwnd);
            return 0;

        case IDM_SAVEAS:
            SaveCanvasWithDialog(hwnd);
            return 0;

        case IDM_ABOUT:
            ShowAbout(hwnd);
            return 0;

        case IDM_EXIT:
            DestroyWindow(hwnd);
            return 0;
        }
        break;

    case WM_PAINT:
        {
            PAINTSTRUCT paintStruct;
            HDC hdc = BeginPaint(hwnd, &paintStruct);
            PaintWindow(hwnd, hdc, &paintStruct.rcPaint);
            EndPaint(hwnd, &paintStruct);
        }
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_DESTROY:
        DestroyCanvas();
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcA(hwnd, message, wParam, lParam);
}

static HMENU CreateAppMenu(void) {
    HMENU menu = CreateMenu();
    HMENU fileMenu = CreatePopupMenu();
    HMENU helpMenu = CreatePopupMenu();

    if (fileMenu != 0) {
        AppendMenuA(fileMenu, MF_STRING, IDM_NEW, "&New");
        AppendMenuA(fileMenu, MF_STRING, IDM_SAVEAS, "&Save As...");
        AppendMenuA(fileMenu, MF_SEPARATOR, 0, 0);
        AppendMenuA(fileMenu, MF_STRING, IDM_EXIT, "E&xit");
        AppendMenuA(menu, MF_POPUP, (UINT_PTR)fileMenu, "&File");
    }
    if (helpMenu != 0) {
        AppendMenuA(helpMenu, MF_STRING, IDM_ABOUT, "&About");
        AppendMenuA(menu, MF_POPUP, (UINT_PTR)helpMenu, "&Help");
    }
    return menu;
}

static int RunApplication(HINSTANCE instance) {
    WNDCLASSA windowClass;
    HWND window;
    MSG message;

    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = WindowProc;
    windowClass.cbClsExtra = 0;
    windowClass.cbWndExtra = 0;
    windowClass.hInstance = instance;
    windowClass.hIcon = LoadIconA(0, IDI_APPLICATION);
    windowClass.hCursor = LoadCursorA(0, IDC_CROSS);
    windowClass.hbrBackground = 0;
    windowClass.lpszMenuName = 0;
    windowClass.lpszClassName = APP_NAME;

    if (RegisterClassA(&windowClass) == 0) {
        return 1;
    }

    window = CreateWindowExA(
        0,
        APP_NAME,
        APP_NAME,
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        900,
        640,
        0,
        CreateAppMenu(),
        instance,
        0
    );

    if (window == 0) {
        return 1;
    }

    ShowWindow(window, SW_SHOWDEFAULT);
    UpdateWindow(window);

    while (GetMessageA(&message, 0, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }

    return (int)message.wParam;
}

#ifndef TINYPAINT_TESTING
void WINAPI WinMainCRTStartup(void) {
    g_instance = GetModuleHandleA(0);
    ExitProcess((UINT)RunApplication(g_instance));
}
#endif