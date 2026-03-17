#define TINYPAINT_TESTING
#include "TinyPaint.c"

#include <stdio.h>

static int g_failures;

#define ASSERT_TRUE(condition, message) \
    do { \
        if (!(condition)) { \
            ++g_failures; \
            printf("FAIL: %s\n", message); \
        } \
    } while (0)

static void ResetCanvasState(void) {
    DestroyCanvas();
    g_activeTool = TOOL_PEN;
    g_activeColor = RGB(0, 0, 0);
}

static void TestResizeAndClear(void) {
    int i;
    ResetCanvasState();

    ASSERT_TRUE(ResizeCanvas(4, 3), "ResizeCanvas should succeed for valid dimensions");
    ASSERT_TRUE(g_canvasPixels != 0, "Canvas pixels should be allocated");

    for (i = 0; i < g_canvasWidth * g_canvasHeight; ++i) {
        g_canvasPixels[i] = RGB(0, 0, 0);
    }
    ClearCanvasSurface();

    for (i = 0; i < g_canvasWidth * g_canvasHeight; ++i) {
        ASSERT_TRUE(g_canvasPixels[i] == RGB(255, 255, 255), "ClearCanvasSurface should set pixels to white");
    }
}

static void TestFloodFillBoundedArea(void) {
    int x;
    int y;
    COLORREF fillColor = RGB(255, 0, 0);
    ResetCanvasState();

    ASSERT_TRUE(ResizeCanvas(5, 5), "ResizeCanvas should succeed for flood fill test");
    ClearCanvasSurface();

    for (x = 0; x < 5; ++x) {
        g_canvasPixels[x] = RGB(0, 0, 0);
        g_canvasPixels[4 * 5 + x] = RGB(0, 0, 0);
    }
    for (y = 0; y < 5; ++y) {
        g_canvasPixels[y * 5] = RGB(0, 0, 0);
        g_canvasPixels[y * 5 + 4] = RGB(0, 0, 0);
    }

    ASSERT_TRUE(FloodFillCanvas(2, 2, fillColor), "FloodFillCanvas should succeed in enclosed area");

    for (y = 1; y <= 3; ++y) {
        for (x = 1; x <= 3; ++x) {
            ASSERT_TRUE(g_canvasPixels[y * 5 + x] == fillColor, "Flood fill should paint interior region");
        }
    }

    for (x = 0; x < 5; ++x) {
        ASSERT_TRUE(g_canvasPixels[x] == RGB(0, 0, 0), "Flood fill should not cross top border");
        ASSERT_TRUE(g_canvasPixels[4 * 5 + x] == RGB(0, 0, 0), "Flood fill should not cross bottom border");
    }
}

static void TestDrawStrokePaintsPixels(void) {
    POINT from;
    POINT to;
    int x;
    int paintedCount = 0;
    COLORREF color = RGB(0, 0, 255);

    ResetCanvasState();
    ASSERT_TRUE(ResizeCanvas(8, 8), "ResizeCanvas should succeed for stroke test");
    ClearCanvasSurface();

    g_activeTool = TOOL_PEN;
    g_activeColor = color;
    from.x = 1;
    from.y = 1;
    to.x = 6;
    to.y = 1;

    DrawStroke(from, to);

    for (x = 1; x <= 6; ++x) {
        if (g_canvasPixels[1 * g_canvasWidth + x] == color) {
            ++paintedCount;
        }
    }
    ASSERT_TRUE(paintedCount >= 4, "DrawStroke should paint most pixels on a horizontal line");
}

int main(void) {
    TestResizeAndClear();
    TestFloodFillBoundedArea();
    TestDrawStrokePaintsPixels();
    DestroyCanvas();

    if (g_failures == 0) {
        printf("All TinyPaint unit tests passed.\n");
        return 0;
    }

    printf("TinyPaint unit tests failed: %d\n", g_failures);
    return 1;
}