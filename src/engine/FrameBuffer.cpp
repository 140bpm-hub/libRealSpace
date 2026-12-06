#include "precomp.h"
#include "FrameBuffer.h"
#include "HDArtPack.h"

FrameBuffer::FrameBuffer(int w, int h) {
    this->framebuffer = new uint8_t[w * h]();
    this->width = w;
    this->height = h;
}
FrameBuffer::~FrameBuffer() {
    delete this->hd;
    this->hd = nullptr;
    delete[] this->hd_scratch;
    this->hd_scratch = nullptr;
    if (this->framebuffer == nullptr)
        return;
    delete[] (this->framebuffer);
    this->framebuffer = nullptr;
    this->width = 0;
    this->height = 0;
}
void FrameBuffer::clear() {
    memset(this->framebuffer, 255, this->width * this->height);
    if (this->hasHD()) {
        this->hd->clear();
        if (this->hd_true_dirty) {
            std::fill(this->hd_true.begin(), this->hd_true.end(), Texel{});
            this->hd_true_dirty = false;
        }
    }
}
void FrameBuffer::fillWithColor(uint8_t color) {
    memset(this->framebuffer, color, this->width * this->height);
    if (this->hasHD()) {
        this->hd->fillWithColor(color);
        if (this->hd_true_dirty) {
            std::fill(this->hd_true.begin(), this->hd_true.end(), Texel{});
            this->hd_true_dirty = false;
        }
    }
}
bool FrameBuffer::drawShape(RLEShape *shape) {
    if (shape != nullptr) {
        size_t byteRead = 0;
        shape->buffer_size.x = this->width;
        shape->buffer_size.y = this->height;
        bool result = shape->Expand(this->framebuffer, &byteRead);
        if (this->hasHD()) {
            this->hdShape(shape, false, 0, 0, 0, 0);
        }
        return result;
    }
    return (false);
}
bool FrameBuffer::drawShapeWithBox(RLEShape *shape, int bx1, int bx2, int by1, int by2) {
    if (shape != nullptr) {
        size_t byteRead = 0;
        shape->buffer_size.x = this->width;
        shape->buffer_size.y = this->height;
        bool result = shape->ExpandWithBox(this->framebuffer, &byteRead, bx1, bx2, by1, by2);
        if (this->hasHD()) {
            this->hdShape(shape, true, bx1, bx2, by1, by2);
        }
        return result;
    }
    return (false);
}
void FrameBuffer::fillLineColor(size_t lineIndex, uint8_t color) {
    memset(this->framebuffer + lineIndex * this->width, color, this->width);
    if (this->hasHD()) {
        for (int i = 0; i < this->hd_scale; i++) {
            this->hd->fillLineColor(lineIndex * this->hd_scale + i, color);
        }
    }
}
void FrameBuffer::putPixel(int x, int y, uint8_t color) {
    if (x < 0 || x >= this->width || y < 0 || y >= this->height)
        return;
    this->framebuffer[(y * this->width) + x] = color;
}
void FrameBuffer::plot_pixel(int x, int y, uint8_t color) {
    if (x < 0 || x >= this->width || y < 0 || y >= this->height)
        return;
    this->framebuffer[(y * this->width) + x] = color;
    if (this->hasHD()) {
        this->hdBlock(x, y, color);
    }
}

/**************************************************************************
 *  line                                                                  *
 *    draws a line using Bresenham's line-drawing algorithm, which uses   *
 *    no multiplication or division.                                      *
 **************************************************************************/

void FrameBuffer::line(int x1, int y1, int x2, int y2, uint8_t color) {
    this->lineWithBoxWithSkip(x1, y1, x2, y2, color, 0, this->width, 0, this->height, 1);
}
void FrameBuffer::lineThick(int x1, int y1, int x2, int y2, uint8_t color, int thickness) {
    if (thickness <= 1) {
        line(x1, y1, x2, y2, color);
        return;
    }
    int half = thickness / 2;
    if (this->hasHD()) {
        int s = this->hd_scale;
        this->hdLine(x1, y1, x2, y2, color, -1, this->width, -1, this->height, 1, (2 * half + 1) * s - s / 2);
    }
    int dx = abs(x2 - x1), sx = x1 < x2 ? 1 : -1;
    int dy = -abs(y2 - y1), sy = y1 < y2 ? 1 : -1;
    int err = dx + dy;
    while (true) {
        for (int oy = -half; oy <= half; oy++)
            for (int ox = -half; ox <= half; ox++)
                putPixel(x1 + ox, y1 + oy, color);
        if (x1 == x2 && y1 == y2) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x1 += sx; }
        if (e2 <= dx) { err += dx; y1 += sy; }
    }
}
void FrameBuffer::lineWithSkip(int x1, int y1, int x2, int y2, uint8_t color, int skip) {
    this->lineWithBoxWithSkip(x1, y1, x2, y2, color, 0, this->width, 0, this->height, skip);
}
void FrameBuffer::lineWithBox(int x1, int y1, int x2, int y2, uint8_t color, int bx1, int bx2, int by1, int by2) {
    this->lineWithBoxWithSkip(x1, y1, x2, y2, color, bx1, bx2, by1, by2, 1);
}

void FrameBuffer::lineWithBoxWithSkip(int x1, int y1, int x2, int y2, uint8_t color, int bx1, int bx2, int by1, int by2, int skip) {
    if (x1 > this->width || x2 > this->width || y1 > this->height || y2 > this->height)
        return;
    if (skip < 1)
        skip = 1;
    if (this->hasHD()) {
        this->hdLine(x1, y1, x2, y2, color, bx1, bx2, by1, by2, skip, 0);
    }
    int i, dx, dy, sdx, sdy, dxabs, dyabs, x, y, px, py;

    dx = x2 - x1; /* the horizontal distance of the line */
    dy = y2 - y1; /* the vertical distance of the line */
    dxabs = abs(dx);
    dyabs = abs(dy);
    sdx = sgn(dx);
    sdy = sgn(dy);
    x = dyabs >> 1;
    y = dxabs >> 1;
    px = x1;
    py = y1;

    if (dxabs >= dyabs) /* the line is more horizontal than vertical */
    {
        for (i = 0; i < dxabs; i++) {
            y += dyabs;
            if (y >= dxabs) {
                y -= dxabs;
                py += sdy;
            }
            px += sdx;
            if (i % skip == 0) {
                if (px >= bx1 && px <= bx2 && py >= by1 && py <= by2) {
                    putPixel(px, py, color);
                }
            }
        }
    } else /* the line is more vertical than horizontal */
    {
        for (i = 0; i < dyabs; i++) {
            x += dxabs;
            if (x >= dyabs) {
                x -= dyabs;
                px += sdx;
            }
            py += sdy;
            if (i % skip == 0) {
                if (px >= bx1 && px <= bx2 && py >= by1 && py <= by2) {
                    putPixel(px, py, color);
                }
            }
        }
    }
}

/**************************************************************************
 *  rect_slow                                                             *
 *    Draws a rectangle by calling the line function four times.          *
 **************************************************************************/

void FrameBuffer::rect_slow(int left, int top, int right, int bottom, uint8_t color) {
    line(left, top, right, top, color);
    line(left, top, left, bottom, color);
    line(right, top, right, bottom, color);
    line(left, bottom, right, bottom, color);
}

void FrameBuffer::ellipse(int x, int y, int rx, int ry, uint8_t color) {
    if (rx <= 0 || ry <= 0) {
        this->plot_pixel(x, y, color);
        return;
    }
    if (this->hasHD()) {
        this->hdEllipse(x, y, rx, ry, color);
    }
    long rx2 = (long)rx * rx;
    long ry2 = (long)ry * ry;
    long px = 0;
    long py = 2 * rx2 * ry;
    int ex = 0;
    int ey = ry;
    long decision = ry2 - rx2 * ry + rx2 / 4;
    while (px < py) {
        this->putPixel(x + ex, y + ey, color);
        this->putPixel(x - ex, y + ey, color);
        this->putPixel(x + ex, y - ey, color);
        this->putPixel(x - ex, y - ey, color);
        ex++;
        px += 2 * ry2;
        if (decision < 0) {
            decision += ry2 + px;
        } else {
            ey--;
            py -= 2 * rx2;
            decision += ry2 + px - py;
        }
    }
    decision = (long)(ry2 * (ex + 0.5) * (ex + 0.5) + rx2 * (long)(ey - 1) * (ey - 1) - rx2 * ry2);
    while (ey >= 0) {
        this->putPixel(x + ex, y + ey, color);
        this->putPixel(x - ex, y + ey, color);
        this->putPixel(x + ex, y - ey, color);
        this->putPixel(x - ex, y - ey, color);
        ey--;
        py -= 2 * rx2;
        if (decision > 0) {
            decision += rx2 - py;
        } else {
            ex++;
            px += 2 * ry2;
            decision += rx2 - py + px;
        }
    }
}
void FrameBuffer::circle_slow(int x, int y, int radius, uint8_t color) {
    if (this->hasHD() && radius > 0) {
        this->hdEllipse(x, y, radius, radius, color);
    }
    float n = 0, invradius = 1 / (float)radius;
    int dx = 0, dy = radius - 1;
    uint16_t dxoffset, dyoffset, offset = y * this->width + x;

    while (dx <= dy) {
        dxoffset = dx * this->width;
        dyoffset = dy * this->width;
        if (offset + dy - dxoffset<0) {
            dx++;
            n += invradius;
            dy = (int)((float) radius * sin(acos(n)));
            continue;
        }
        if (offset + dx - dyoffset < 0) {
            dx++;
            n += invradius;
            dy = (int)((float) radius * sin(acos(n)));
            continue;
        }
        if (offset + dy - dxoffset < this->width * this->height &&
            offset + dx - dyoffset < this->width * this->height &&
            offset - dx - dyoffset < this->width * this->height &&
            offset - dy - dxoffset < this->width * this->height &&
            offset + dy + dxoffset < this->width * this->height &&
            offset + dx + dyoffset < this->width * this->height &&
            offset - dx + dyoffset < this->width * this->height &&
            offset - dy + dxoffset < this->width * this->height) {
                this->framebuffer[offset + dy - dxoffset] = color;
                this->framebuffer[offset + dx - dyoffset] = color;
                this->framebuffer[offset - dx - dyoffset] = color;
                this->framebuffer[offset - dy - dxoffset] = color;
                this->framebuffer[offset - dy + dxoffset] = color;
                this->framebuffer[offset - dx + dyoffset] = color;
                this->framebuffer[offset + dx + dyoffset] = color;
                this->framebuffer[offset + dy + dxoffset] = color;
        }
        dx++;
        n += invradius;
        dy = (int)((float) radius * sin(acos(n)));
    }
}
void FrameBuffer::printText(RSFont *font, Point2D *coo, char *text, uint8_t color, size_t start, uint32_t size, size_t interLetterSpace, size_t spaceSize, int justify, int zoneWidth) {
    if (text == nullptr || size == 0) {
        return;
    }
    int spacing = static_cast<int>(interLetterSpace);
    int textWidth = 0;
    for (size_t i = 0; i < size; i++) {
        textWidth += this->textGlyphAdvance(font, text[start + i]);
    }
    textWidth += (static_cast<int>(size) - 1) * spacing;
    int x = coo->x;
    if (justify == TEXT_JUSTIFY_CENTER) {
        x += (zoneWidth - textWidth) / 2;
    } else if (justify == TEXT_JUSTIFY_RIGHT) {
        x += zoneWidth - textWidth;
    }
    RLEShape *letter = font->GetShapeForChar('A');
    int anchorY = coo->y + 1;
    if (letter != nullptr) {
        anchorY += letter->topDist;
    }
    for (size_t i = 0; i < size; i++) {
        char c = text[start + i];
        RLEShape *shape = font->GetShapeForChar(c);
        if (c > 31 && c != ' ' && shape != nullptr) {
            Point2D saved = shape->position;
            Point2D position;
            position.x = x - shape->leftDist;
            position.y = anchorY - shape->topDist;
            shape->SetPosition(&position);
            shape->SetColorOffset(color);
            this->hd_text_drawing = true;
            drawShape(shape);
            this->hd_text_drawing = false;
            shape->SetColorOffset(0);
            shape->SetPosition(&saved);
        }
        x += this->textGlyphAdvance(font, c) + spacing;
    }
    coo->x = x;
}

int FrameBuffer::textGlyphAdvance(RSFont *font, char c) {
    RLEShape *shape = font->GetShapeForChar(c == ' ' ? '-' : c);
    // Police sans tiret (image vide, comme dans GAMEFLOW\BWFONT.SHP) : l'espace prend la largeur d'un « A ».
    if (c == ' ' && (shape == nullptr || shape->GetWidth() == 0)) {
        shape = font->GetShapeForChar('A');
    }
    if (shape == nullptr) {
        return 0;
    }
    return shape->rightDist;
}

int32_t FrameBuffer::getJustifiedTextWidth(RSFont *font, const std::string &text, int interLetterSpace) {
    int32_t width = 0;
    for (char c : text) {
        width += this->textGlyphAdvance(font, c);
    }
    if (!text.empty()) {
        width += ((int32_t)text.size() - 1) * interLetterSpace;
    }
    return width;
}

void FrameBuffer::printTextFixedWidth(RSFont *font, Point2D coo, std::string text, uint8_t color) {
    int32_t width;
    RLEShape *shape = font->GetShapeForChar('A');
    if (shape == nullptr) {
        shape = font->GetShapeForChar('0');
    }
    width = shape->GetWidth();
    this->printText_SM(font, &coo, (char *)text.c_str(), color, 0, (uint32_t)text.size(), 2, width, true, true);
}

void FrameBuffer::printText(RSFont *font, Point2D coo, std::string text, uint8_t color) {
    int32_t width;
    RLEShape *shape = font->GetShapeForChar('A');
    if (shape == nullptr) {
        shape = font->GetShapeForChar('0');
    }
    width = shape->GetWidth()-2;
    this->printText(font, &coo, (char *)text.c_str(), color, 0, (uint32_t)text.size(), 1, width);
}
void FrameBuffer::printText_SM(RSFont *font, Point2D *coo, char *text, uint8_t color, size_t start, uint32_t size, size_t interLetterSpace, size_t spaceSize, bool isSmall, bool fixedWidth) {

    if (text == NULL)
        return;

    if (size <= 0)
        return;
    int startx = coo->x;
    if (coo->y < 0)
        return;
    if (coo->y > this->height)
        return;
    if (coo->x < 0)
        return;
    if (coo->x > this->width)
        return;
    std::vector<int> lineWidths;
    int curW = 0;
    for (size_t i = 0; i < size; i++) {
        char c = text[start + i];
        if (c == '\n') {
            lineWidths.push_back(curW);
            curW = 0;
            continue;
        }
        if (c == ' ') { 
            curW += (int)spaceSize;
            continue;
        }
        RLEShape *s = font->GetShapeForChar(c);
        if (s == nullptr) continue;
        curW += fixedWidth ? s->GetHeight() : (s->GetWidth() + (int)interLetterSpace - 1);
    }
    lineWidths.push_back(curW);

    int maxWidth = *std::max_element(lineWidths.begin(), lineWidths.end());
    int lineIndex = 0;
    coo->x = startx + (maxWidth - lineWidths[0]) / 2;
    for (size_t i = 0; i < size; i++) {

        char chartoDraw = text[start + i];
        if (chartoDraw == ' ') {
            coo->x += static_cast<int32_t>(spaceSize);
            continue;
        }
        RLEShape *shape = font->GetShapeForChar(chartoDraw);
        if (shape == nullptr) {
            continue;
        }
        shape->SetColorOffset(color);
        
        int32_t lineHeight = coo->y;
        coo->y -= shape->GetHeight();

        if (isSmall && (chartoDraw == 'p' || chartoDraw == 'y' || chartoDraw == 'g' || chartoDraw == 'q' || chartoDraw == 'j')) {
            RLEShape *sp = font->GetShapeForChar(chartoDraw);
            RLEShape *spA = font->GetShapeForChar('a');
            int diff =  sp->GetHeight() - spA->GetHeight();
            coo->y += diff;
        }
        if (chartoDraw == '\n') {
            RLEShape *sp = font->GetShapeForChar('A');
            coo->y += sp->GetHeight() + 2;
            lineHeight = coo->y;
            lineIndex++;
            coo->x = startx + (maxWidth - lineWidths[lineIndex]) / 2;
        }
        if (coo->y < 0)
            continue;
        if (coo->y > this->height)
            continue;
        if (coo->x < 0)
            continue;
        bool isOutOfBounds = false;
        if (coo->x + static_cast<int32_t>(spaceSize) > this->width) {
            RLEShape *sp = font->GetShapeForChar('A');
            coo->x = startx;
            coo->y += sp->GetHeight() + 2;
            lineHeight = coo->y;
            lineIndex++;
            isOutOfBounds = true;
        }
        shape->SetPosition(coo);
        this->hd_text_drawing = true;
        drawShape(shape);
        this->hd_text_drawing = false;
        coo->y = lineHeight;
        if (isOutOfBounds) {
            coo->y += shape->GetHeight();
        }

        if (chartoDraw == ' ') {
            coo->x += static_cast<int32_t>(spaceSize);
        } else {
            if (!fixedWidth) {
                coo->x = static_cast<int32_t>(coo->x + shape->GetWidth() + interLetterSpace-1);
            } else {
                coo->x = static_cast<int32_t>(coo->x + shape->GetHeight());
            }
        }
    }
}
void FrameBuffer::blit(uint8_t *srcBuffer, int x, int y, int w, int h) {
    if (this->hasHD()) {
        this->hdCopyRect(x, y, w, h, srcBuffer, w, false, 0);
    }
    int startRow = (y < 0) ? -y : 0;
    int startCol = (x < 0) ? -x : 0;
    int endCol   = (std::min)(w, this->width - x);

    if (endCol <= startCol) return;
    int len = endCol - startCol;

    for (int row = startRow; row < h; ++row) {
        int destRow = y + row;
        if (destRow >= this->height) break;
        memcpy(framebuffer + destRow * this->width + x + startCol,
               srcBuffer   + row * w              +     startCol,
               len);
    }
}
void FrameBuffer::blitWithMask(uint8_t *srcBuffer, int x, int y, int width, int height, uint8_t maxk) {
    if (this->hasHD()) {
        this->hdCopyRect(x, y, width, height, srcBuffer, width, true, maxk);
    }
    int startRow = (y < 0) ? -y : 0;
    int startCol = (x < 0) ? -x : 0;
    int endCol   = (std::min)(width, this->width - x);

    if (endCol <= startCol) return;

    for (int row = startRow; row < height; ++row) {
        int destRow = y + row;
        if (destRow >= this->height) break;

        const uint8_t* src_row = srcBuffer   + row * width  + startCol;
        uint8_t*       dst_row = framebuffer  + destRow * this->width + x + startCol;
        int len = endCol - startCol;

        int i = 0;
        while (i < len) {
            if (src_row[i] == maxk) { i++; continue; }
            int span_start = i;
            while (i < len && src_row[i] != maxk) i++;
            memcpy(dst_row + span_start, src_row + span_start, i - span_start);
        }
    }
}
void FrameBuffer::blitWithMaskAndOffset(uint8_t *srcBuffer, int x, int y, int width, int height, uint8_t maxk, uint8_t offset) {
    int startRow = (y < 0) ? -y : 0;
    int startCol = (x < 0) ? -x : 0;
    int endCol   = (std::min)(width, this->width - x);

    if (endCol <= startCol) return;

    for (int row = startRow; row < height; ++row) {
        int destRow = y + row;
        if (destRow >= this->height) break;

        const uint8_t* src_row = srcBuffer  + row * width       + startCol;
        uint8_t*       dst_row = framebuffer + destRow * this->width + x + startCol;
        int len = endCol - startCol;

        for (int i = 0; i < len; ++i) {
            if (src_row[i] != maxk) {
                dst_row[i] = src_row[i] + offset;
                if (this->hasHD()) {
                    this->hdBlock(x + startCol + i, destRow, dst_row[i]);
                }
            }
        }
    }
}
void FrameBuffer::blitLargeBuffer(uint8_t *srcBuffer, int srcWidth, int srcHeight, int srcX, int srcY, int destX, int destY, int width, int height) {
    int startCol = (std::max)({0, -srcX, -destX});
    int endCol   = (std::min)({width, srcWidth - srcX, this->width - destX});
    if (endCol <= startCol) return;

    int startRow = (std::max)({0, -srcY, -destY});
    int endRow   = (std::min)({height, srcHeight - srcY, this->height - destY});

    for (int row = startRow; row < endRow; ++row) {
        const uint8_t* src_row = srcBuffer      + (srcY + row) * srcWidth  + srcX + startCol;
        uint8_t*       dst_row = this->framebuffer + (destY + row) * this->width + destX + startCol;
        int len = endCol - startCol;

        int i = 0;
        while (i < len) {
            if (src_row[i] == 255) { i++; continue; }
            int span_start = i;
            while (i < len && src_row[i] != 255) i++;
            memcpy(dst_row + span_start, src_row + span_start, i - span_start);
            if (this->hasHD()) {
                for (int k = span_start; k < i; k++) {
                    this->hdBlock(destX + startCol + k, destY + row, dst_row[k]);
                }
            }
        }
    }
}
Texel *FrameBuffer::getTexture(VGAPalette *palette) { 
    Texel *texture = new Texel[this->width * this->height];
    for (int i = 0; i < this->width * this->height; i++) {
        Texel entry = palette->colors[this->framebuffer[i]];
        texture[i] = entry;
    }
    return texture;    
}

int32_t FrameBuffer::getTextWidth(RSFont *font, std::string &text) { 
    int32_t spaceWidth = font->GetShapeForChar('A') ? font->GetShapeForChar('A')->GetWidth() : font->GetShapeForChar('0')->GetWidth();
    int w = 0;
    spaceWidth -= 2;
    for (char c : text) {
        if (c == ' ') { w += spaceWidth; continue; }
        RLEShape *s = font->GetShapeForChar(c);
        if (s == nullptr) continue;
        w += s->GetWidth() + 2 - 1;
    }
    return w;
}

// ---------------------------------------------------------------------------
// HD shadow
// ---------------------------------------------------------------------------
void FrameBuffer::setHDScale(int scale, bool resync) {
    if (scale <= 1) {
        this->hd_active = false;
        return;
    }
    if (this->hd == nullptr || this->hd_scale != scale) {
        delete this->hd;
        this->hd = new FrameBuffer(this->width * scale, this->height * scale);
        this->hd_scale = scale;
        this->hd->clear();
    }
    if (this->hd_scratch == nullptr || this->hd_scratch_size != this->width * this->height) {
        delete[] this->hd_scratch;
        this->hd_scratch_size = this->width * this->height;
        this->hd_scratch = new uint8_t[this->hd_scratch_size];
        memset(this->hd_scratch, 255, this->hd_scratch_size);
    }
    if (!this->hd_active) {
        // The HD shadow was not following while off: resynchronise it.
        this->hd_active = true;
        if (resync) {
            this->hdCopyRect(0, 0, this->width, this->height, this->framebuffer, this->width, false, 0);
        }
    }
}

void FrameBuffer::hdBlock(int x, int y, uint8_t color) {
    if (x < 0 || x >= this->width || y < 0 || y >= this->height) {
        return;
    }
    const int s = this->hd_scale;
    uint8_t *row = this->hd->framebuffer + (size_t)(y * s) * this->hd->width + x * s;
    for (int j = 0; j < s; j++) {
        memset(row, color, s);
        row += this->hd->width;
    }
}

// Enlarges the pixels of src (logical size) that land in this framebuffer.
void FrameBuffer::hdCopyRect(int x, int y, int w, int h, const uint8_t *src, int srcPitch, bool useMask, uint8_t mask) {
    if (src == nullptr) {
        return;
    }
    int r0 = (std::max)(0, -y);
    int r1 = (std::min)(h, this->height - y);
    int c0 = (std::max)(0, -x);
    int c1 = (std::min)(w, this->width - x);
    for (int r = r0; r < r1; r++) {
        const uint8_t *srow = src + (size_t)r * srcPitch;
        for (int c = c0; c < c1; c++) {
            uint8_t v = srow[c];
            if (useMask && v == mask) {
                continue;
            }
            this->hdBlock(x + c, y + r, v);
        }
    }
}

// Bresenham line on the HD grid. Logical coordinates are mapped to the centre
// of their HD block, the clip box and the dash pattern keep their logical size.
void FrameBuffer::hdLine(int x1, int y1, int x2, int y2, uint8_t color, int bx1, int bx2, int by1, int by2, int skip, int thickness) {
    const int s = this->hd_scale;
    FrameBuffer *dst = this->hd;
    if (thickness <= 0) {
        thickness = this->hd_line_thickness > 0 ? this->hd_line_thickness : s;
    }
    if (skip < 1) {
        skip = 1;
    }
    int hx1 = x1 * s + s / 2, hy1 = y1 * s + s / 2;
    int hx2 = x2 * s + s / 2, hy2 = y2 * s + s / 2;
    int hbx1 = (std::max)(0, bx1 * s), hbx2 = (std::min)(dst->width - 1, bx2 * s + s - 1);
    int hby1 = (std::max)(0, by1 * s), hby2 = (std::min)(dst->height - 1, by2 * s + s - 1);
    if (hbx1 > hbx2 || hby1 > hby2) {
        return;
    }
    const int lo = -(thickness / 2);
    const int hi = lo + thickness;
    int dx = abs(hx2 - hx1), sx = hx1 < hx2 ? 1 : -1;
    int dy = -abs(hy2 - hy1), sy = hy1 < hy2 ? 1 : -1;
    int err = dx + dy;
    int step = 0;
    int px = hx1, py = hy1;
    while (true) {
        if (((step / s) % skip) == 0) {
            int xa = (std::max)(px + lo, hbx1), xb = (std::min)(px + hi - 1, hbx2);
            int ya = (std::max)(py + lo, hby1), yb = (std::min)(py + hi - 1, hby2);
            for (int yy = ya; yy <= yb; yy++) {
                if (xb >= xa) {
                    memset(dst->framebuffer + (size_t)yy * dst->width + xa, color, xb - xa + 1);
                }
            }
        }
        if (px == hx2 && py == hy2) {
            break;
        }
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; px += sx; }
        if (e2 <= dx) { err += dx; py += sy; }
        step++;
    }
}

void FrameBuffer::hdEllipse(int x, int y, int rx, int ry, uint8_t color) {
    const int s = this->hd_scale;
    int thickness = this->hd_line_thickness > 0 ? this->hd_line_thickness : s;
    int cx = x * s + s / 2;
    int cy = y * s + s / 2;
    int lo = -(thickness / 2);
    for (int d = lo; d < lo + thickness; d++) {
        int hrx = rx * s + d;
        int hry = ry * s + d;
        if (hrx > 0 && hry > 0) {
            this->hd->ellipse(cx, cy, hrx, hry, color);
        }
    }
}

// Expands the shape a second time into a scratch buffer of logical size and
// copies its pixels enlarged into the HD shadow. Only the rows the shape can
// touch are scanned and cleaned again.
void FrameBuffer::hdShape(RLEShape *shape, bool withBox, int bx1, int bx2, int by1, int by2) {
    if (this->hd_scratch == nullptr) {
        return;
    }
    size_t byteRead = 0;
    shape->buffer_size.x = this->width;
    shape->buffer_size.y = this->height;
    if (withBox) {
        shape->ExpandWithBox(this->hd_scratch, &byteRead, bx1, bx2, by1, by2);
    } else {
        shape->Expand(this->hd_scratch, &byteRead);
    }
    // Generous range: RLE fragments are placed relative to topDist and may
    // wrap to the next row, so take one shape height of margin on each side.
    const int h = (std::max)(1, shape->GetHeight());
    int y0 = shape->position.y - h - 2;
    int y1 = shape->position.y + 2 * h + 2;
    y0 = (std::max)(0, y0);
    y1 = (std::min)(this->height - 1, y1);
    if (this->hd_smooth_shapes || (this->hd_smooth_text && this->hd_text_drawing)) {
        this->hdSmoothRegion(y0, y1);
        return;
    }
    if (this->hd_art || this->hd_filter_art) {
        this->hdFilteredRegion(shape, y0, y1);
        return;
    }
    for (int yy = y0; yy <= y1; yy++) {
        uint8_t *row = this->hd_scratch + (size_t)yy * this->width;
        for (int xx = 0; xx < this->width; xx++) {
            if (row[xx] != 255) {
                this->hdBlock(xx, yy, row[xx]);
                row[xx] = 255;
            }
        }
    }
}

void FrameBuffer::blit(FrameBuffer *src, int x, int y) {
    if (src == nullptr) {
        return;
    }
    if (this->hasHD() && src->hasHD() && src->hd_scale == this->hd_scale) {
        const int s = this->hd_scale;
        this->hd_active = false;
        this->blit(src->framebuffer, x, y, src->width, src->height);
        this->hd_active = true;
        this->hd->blit(src->hd->framebuffer, x * s, y * s, src->hd->width, src->hd->height);
        return;
    }
    this->blit(src->framebuffer, x, y, src->width, src->height);
}

void FrameBuffer::blitWithMask(FrameBuffer *src, int x, int y, uint8_t mask) {
    if (src == nullptr) {
        return;
    }
    if (this->hasHD() && src->hasHD() && src->hd_scale == this->hd_scale) {
        const int s = this->hd_scale;
        this->hd_active = false;
        this->blitWithMask(src->framebuffer, x, y, src->width, src->height, mask);
        this->hd_active = true;
        this->hd->blitWithMask(src->hd->framebuffer, x * s, y * s, src->hd->width, src->hd->height, mask);
        return;
    }
    this->blitWithMask(src->framebuffer, x, y, src->width, src->height, mask);
}

// Draws the pixels of the scratch buffer (rows y0..y1) into the HD shadow
// with an interpolated outline, then cleans the scratch rows.
bool FrameBuffer::hdScanRegion(int y0, int y1, int &minx, int &maxx, int &miny, int &maxy) {
    minx = this->width; maxx = -1; miny = this->height; maxy = -1;
    for (int yy = y0; yy <= y1; yy++) {
        const uint8_t *row = this->hd_scratch + (size_t)yy * this->width;
        for (int xx = 0; xx < this->width; xx++) {
            if (row[xx] != 255) {
                minx = (std::min)(minx, xx);
                maxx = (std::max)(maxx, xx);
                miny = (std::min)(miny, yy);
                maxy = (std::max)(maxy, yy);
            }
        }
    }
    return maxx >= 0;
}

void FrameBuffer::hdSmoothRegion(int y0, int y1) {
    int minx, maxx, miny, maxy;
    if (!this->hdScanRegion(y0, y1, minx, maxx, miny, maxy)) {
        return;
    }
    const int s = this->hd_scale;
    const uint8_t *sc = this->hd_scratch;
    const int w = this->width;
    auto at = [&](int x, int y) -> uint8_t {
        if (x < minx || x > maxx || y < miny || y > maxy) {
            return 255;
        }
        return sc[(size_t)y * w + x];
    };
    FrameBuffer *dst = this->hd;
    const int hx0 = minx * s, hx1 = (maxx + 1) * s - 1;
    const int hy0 = miny * s, hy1 = (maxy + 1) * s - 1;
    for (int Y = hy0; Y <= hy1; Y++) {
        float v = (Y + 0.5f) / s - 0.5f;
        int ly = (int)floorf(v);
        float fy = v - ly;
        for (int X = hx0; X <= hx1; X++) {
            float u = (X + 0.5f) / s - 0.5f;
            int lx = (int)floorf(u);
            float fx = u - lx;
            uint8_t c00 = at(lx, ly), c10 = at(lx + 1, ly), c01 = at(lx, ly + 1), c11 = at(lx + 1, ly + 1);
            float w00 = (1 - fx) * (1 - fy), w10 = fx * (1 - fy), w01 = (1 - fx) * fy, w11 = fx * fy;
            float coverage = (c00 != 255 ? w00 : 0) + (c10 != 255 ? w10 : 0) + (c01 != 255 ? w01 : 0) + (c11 != 255 ? w11 : 0);
            if (coverage < 0.5f) {
                continue;
            }
            uint8_t color = at(X / s, Y / s);
            if (color == 255) {
                float best = -1.0f;
                if (c00 != 255 && w00 > best) { best = w00; color = c00; }
                if (c10 != 255 && w10 > best) { best = w10; color = c10; }
                if (c01 != 255 && w01 > best) { best = w01; color = c01; }
                if (c11 != 255 && w11 > best) { best = w11; color = c11; }
            }
            dst->framebuffer[(size_t)Y * dst->width + X] = color;
        }
    }
    for (int yy = miny; yy <= maxy; yy++) {
        memset(this->hd_scratch + (size_t)yy * w + minx, 255, maxx - minx + 1);
    }
}

void FrameBuffer::blitLogical(FrameBuffer *src, int x, int y) {
    if (src == nullptr) {
        return;
    }
    bool active = this->hd_active;
    this->hd_active = false;
    this->blit(src->framebuffer, x, y, src->width, src->height);
    this->hd_active = active;
}

namespace {
// Scale2x / Scale3x (AdvMAME): enlarges a palette picture without inventing
// colours, rounding the staircases of edges between two colours.
void scale2x(const std::vector<uint8_t> &src, int w, int h, std::vector<uint8_t> &dst) {
    dst.resize((size_t)w * 2 * h * 2);
    auto P = [&](int x, int y) { x = (std::max)(0, (std::min)(w - 1, x)); y = (std::max)(0, (std::min)(h - 1, y)); return src[(size_t)y * w + x]; };
    const int W = w * 2;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint8_t B = P(x, y - 1), D = P(x - 1, y), E = P(x, y), F = P(x + 1, y), H = P(x, y + 1);
            uint8_t e0 = E, e1 = E, e2 = E, e3 = E;
            if (B != H && D != F) {
                e0 = D == B ? D : E;
                e1 = B == F ? F : E;
                e2 = D == H ? D : E;
                e3 = H == F ? F : E;
            }
            dst[(size_t)(2 * y) * W + 2 * x] = e0;
            dst[(size_t)(2 * y) * W + 2 * x + 1] = e1;
            dst[(size_t)(2 * y + 1) * W + 2 * x] = e2;
            dst[(size_t)(2 * y + 1) * W + 2 * x + 1] = e3;
        }
    }
}
void scale3x(const std::vector<uint8_t> &src, int w, int h, std::vector<uint8_t> &dst) {
    dst.resize((size_t)w * 3 * h * 3);
    auto P = [&](int x, int y) { x = (std::max)(0, (std::min)(w - 1, x)); y = (std::max)(0, (std::min)(h - 1, y)); return src[(size_t)y * w + x]; };
    const int W = w * 3;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint8_t A = P(x - 1, y - 1), B = P(x, y - 1), C = P(x + 1, y - 1);
            uint8_t D = P(x - 1, y), E = P(x, y), F = P(x + 1, y);
            uint8_t G = P(x - 1, y + 1), H = P(x, y + 1), I = P(x + 1, y + 1);
            uint8_t e[9] = {E, E, E, E, E, E, E, E, E};
            if (B != H && D != F) {
                e[0] = D == B ? D : E;
                e[1] = (D == B && E != C) || (B == F && E != A) ? B : E;
                e[2] = B == F ? F : E;
                e[3] = (D == B && E != G) || (D == H && E != A) ? D : E;
                e[5] = (B == F && E != I) || (H == F && E != C) ? F : E;
                e[6] = D == H ? D : E;
                e[7] = (D == H && E != I) || (H == F && E != G) ? H : E;
                e[8] = H == F ? F : E;
            }
            for (int j = 0; j < 3; j++)
                for (int i = 0; i < 3; i++)
                    dst[(size_t)(3 * y + j) * W + 3 * x + i] = e[j * 3 + i];
        }
    }
}
}

// Draws the scratch pixels (rows y0..y1) through the pixel-art filter.
void FrameBuffer::hdFilteredRegion(RLEShape *shape, int y0, int y1) {
    int minx, maxx, miny, maxy;
    if (!this->hdScanRegion(y0, y1, minx, maxx, miny, maxy)) {
        return;
    }
    const int s = this->hd_scale;
    const int w = this->width;
    // The key includes a hash of the pixels: animated shapes or colour
    // offsets give a new entry instead of a stale picture.
    uint64_t hash = 1469598103934665603ULL;
    for (int yy = miny; yy <= maxy; yy++) {
        const uint8_t *row = this->hd_scratch + (size_t)yy * w;
        for (int xx = minx; xx <= maxx; xx++) {
            hash = (hash ^ row[xx]) * 1099511628211ULL;
        }
    }
    char keybuf[128];
    snprintf(keybuf, sizeof(keybuf), "%p/%d/%d/%d/%d/%d/%d/%d/%llx", (void *)shape->data, shape->position.x, shape->position.y,
             minx, miny, maxx, maxy, s, (unsigned long long)hash);
    std::string key(keybuf);
    auto it = this->hd_art_cache.find(key);
    if (it == this->hd_art_cache.end()) {
        if (this->hd_art_cache.size() > 2048) {
            this->hd_art_cache.clear();
        }
        HDArtEntry entry;
        entry.x0 = minx * s;
        entry.y0 = miny * s;
        entry.w = (maxx - minx + 1) * s;
        entry.h = (maxy - miny + 1) * s;
        const int rw = maxx - minx + 1, rh = maxy - miny + 1;
        const HDArtImage *image = nullptr;
        if (this->hd_art && this->hd_palette != nullptr) {
            HDArtPack &pack = HDArtPack::instance();
            const uint8_t *region = this->hd_scratch + (size_t)miny * w + minx;
            if (pack.dump_enabled) {
                pack.dump(hash, rw, rh, region, w, (const uint8_t *)this->hd_palette->colors);
            }
            if (pack.load_enabled) {
                image = pack.find(hash, rw, rh);
            }
        }
        if (image != nullptr) {
            this->buildReplacement(entry, image, this->hd_scratch + (size_t)miny * w + minx, w, rw, rh);
            it = this->hd_art_cache.emplace(key, std::move(entry)).first;
        } else if (!this->hd_filter_art) {
            entry.pixels.resize((size_t)entry.w * entry.h);
            for (int Y = 0; Y < entry.h; Y++)
                for (int X = 0; X < entry.w; X++)
                    entry.pixels[(size_t)Y * entry.w + X] = this->hd_scratch[(size_t)(miny + Y / s) * w + minx + X / s];
            it = this->hd_art_cache.emplace(key, std::move(entry)).first;
        }
    }
    if (it == this->hd_art_cache.end()) {
        // Source with one transparent pixel of margin, so outer edges get rounded too.
        const int sw = maxx - minx + 3, sh = maxy - miny + 3;
        std::vector<uint8_t> a((size_t)sw * sh, 255), b;
        for (int yy = miny; yy <= maxy; yy++) {
            memcpy(&a[(size_t)(yy - miny + 1) * sw + 1], this->hd_scratch + (size_t)yy * w + minx, maxx - minx + 1);
        }
        int f = 1, cw = sw, ch = sh;
        while (f < s) {
            if (s % 3 == 0 && f * 3 <= s) {
                scale3x(a, cw, ch, b);
                cw *= 3; ch *= 3; f *= 3;
            } else {
                scale2x(a, cw, ch, b);
                cw *= 2; ch *= 2; f *= 2;
            }
            a.swap(b);
        }
        HDArtEntry entry;
        entry.x0 = minx * s;
        entry.y0 = miny * s;
        entry.w = (maxx - minx + 1) * s;
        entry.h = (maxy - miny + 1) * s;
        entry.pixels.resize((size_t)entry.w * entry.h);
        for (int Y = 0; Y < entry.h; Y++) {
            int sy = ((Y + s) * f + f / 2) / s;
            sy = (std::min)(ch - 1, sy);
            for (int X = 0; X < entry.w; X++) {
                int sx = ((X + s) * f + f / 2) / s;
                sx = (std::min)(cw - 1, sx);
                entry.pixels[(size_t)Y * entry.w + X] = a[(size_t)sy * cw + sx];
            }
        }
        it = this->hd_art_cache.emplace(key, std::move(entry)).first;
    }
    const HDArtEntry &e = it->second;
    FrameBuffer *dst = this->hd;
    const bool tc = !e.truecolor.empty();
    if (tc) {
        const size_t n = (size_t)dst->width * dst->height;
        if (this->hd_true.size() != n) {
            this->hd_true.assign(n, Texel{});
        }
        this->hd_true_dirty = true;
    }
    for (int Y = 0; Y < e.h; Y++) {
        int dy = e.y0 + Y;
        if (dy < 0 || dy >= dst->height) continue;
        const uint8_t *src = &e.pixels[(size_t)Y * e.w];
        uint8_t *drow = dst->framebuffer + (size_t)dy * dst->width;
        for (int X = 0; X < e.w; X++) {
            int dx = e.x0 + X;
            if (src[X] != 255 && dx >= 0 && dx < dst->width) {
                drow[dx] = src[X];
                if (tc) {
                    this->hd_true[(size_t)dy * dst->width + dx] = e.truecolor[(size_t)Y * e.w + X];
                }
            }
        }
    }
    for (int yy = miny; yy <= maxy; yy++) {
        memset(this->hd_scratch + (size_t)yy * w + minx, 255, maxx - minx + 1);
    }
}

// Fills entry from an HD replacement picture: resampled to the HD rectangle
// (bilinear when enlarging, box average when shrinking), alpha < 1/2 is
// transparent, every pixel gets the nearest palette index (for the game
// logic and anything drawn over it) and its true colour.
void FrameBuffer::buildReplacement(HDArtEntry &entry, const HDArtImage *image, const uint8_t *orig, int origPitch, int origW, int origH) {
    const Texel *pal = this->hd_palette->colors;
    uint64_t pkey = 1469598103934665603ULL;
    for (int i = 0; i < 256; i++) {
        pkey = (pkey ^ pal[i].r) * 1099511628211ULL;
        pkey = (pkey ^ pal[i].g) * 1099511628211ULL;
        pkey = (pkey ^ pal[i].b) * 1099511628211ULL;
    }
    if (this->hd_quant.empty() || this->hd_quant_key != pkey) {
        this->hd_quant.resize(32 * 32 * 32);
        for (int r = 0; r < 32; r++)
            for (int g = 0; g < 32; g++)
                for (int b = 0; b < 32; b++) {
                    int R = r * 8 + 4, G = g * 8 + 4, B = b * 8 + 4;
                    int best = 0, bestd = INT32_MAX;
                    for (int i = 0; i < 255; i++) {
                        int dr = R - pal[i].r, dg = G - pal[i].g, db = B - pal[i].b;
                        int d = dr * dr * 3 + dg * dg * 4 + db * db * 2;
                        if (d < bestd) { bestd = d; best = i; }
                    }
                    this->hd_quant[(r * 32 + g) * 32 + b] = (uint8_t)best;
                }
        this->hd_quant_key = pkey;
    }
    const int tw = entry.w, th = entry.h;
    const int iw = image->width, ih = image->height;
    entry.pixels.assign((size_t)tw * th, 255);
    entry.truecolor.assign((size_t)tw * th, Texel{});
    const float fx = (float)iw / tw, fy = (float)ih / th;
    // Upscalers often drop the alpha channel: then the outline comes from the
    // original picture, interpolated so it is smooth too.
    bool hasAlpha = false;
    for (size_t i = 3; i < image->rgba.size(); i += 4) {
        if (image->rgba[i] != 255) { hasAlpha = true; break; }
    }
    const int s = this->hd_scale;
    auto origSet = [&](int x, int y) -> float {
        if (x < 0 || y < 0 || x >= origW || y >= origH) return 0.0f;
        return orig[(size_t)y * origPitch + x] != 255 ? 1.0f : 0.0f;
    };
    auto px = [&](int x, int y) -> const uint8_t * {
        x = (std::max)(0, (std::min)(iw - 1, x));
        y = (std::max)(0, (std::min)(ih - 1, y));
        return &image->rgba[((size_t)y * iw + x) * 4];
    };
    for (int Y = 0; Y < th; Y++) {
        for (int X = 0; X < tw; X++) {
            float acc[4] = {0, 0, 0, 0};
            if (fx <= 1.0f && fy <= 1.0f) {
                float u = (X + 0.5f) * fx - 0.5f, v = (Y + 0.5f) * fy - 0.5f;
                int x0 = (int)floorf(u), y0 = (int)floorf(v);
                float ax = u - x0, ay = v - y0;
                const float wts[4] = {(1 - ax) * (1 - ay), ax * (1 - ay), (1 - ax) * ay, ax * ay};
                const uint8_t *p[4] = {px(x0, y0), px(x0 + 1, y0), px(x0, y0 + 1), px(x0 + 1, y0 + 1)};
                for (int k = 0; k < 4; k++) {
                    float a = p[k][3] / 255.0f * wts[k];
                    acc[0] += p[k][0] * a; acc[1] += p[k][1] * a; acc[2] += p[k][2] * a; acc[3] += a;
                }
            } else {
                int xa = (int)(X * fx), xb = (std::max)(xa + 1, (int)((X + 1) * fx));
                int ya = (int)(Y * fy), yb = (std::max)(ya + 1, (int)((Y + 1) * fy));
                int n = 0;
                for (int yy = ya; yy < yb; yy++)
                    for (int xx = xa; xx < xb; xx++) {
                        const uint8_t *p = px(xx, yy);
                        float a = p[3] / 255.0f;
                        acc[0] += p[0] * a; acc[1] += p[1] * a; acc[2] += p[2] * a; acc[3] += a;
                        n++;
                    }
                for (int c = 0; c < 4; c++) acc[c] /= n;
            }
            if (!hasAlpha) {
                float u = (X + 0.5f) / s - 0.5f, v = (Y + 0.5f) / s - 0.5f;
                int x0 = (int)floorf(u), y0 = (int)floorf(v);
                float ax = u - x0, ay = v - y0;
                float cov = origSet(x0, y0) * (1 - ax) * (1 - ay) + origSet(x0 + 1, y0) * ax * (1 - ay) +
                            origSet(x0, y0 + 1) * (1 - ax) * ay + origSet(x0 + 1, y0 + 1) * ax * ay;
                if (cov < 0.5f || acc[3] <= 0.0f) {
                    continue;
                }
            } else if (acc[3] < 0.5f) {
                continue;
            }
            uint8_t r = (uint8_t)(std::min)(255.0f, acc[0] / acc[3] + 0.5f);
            uint8_t g = (uint8_t)(std::min)(255.0f, acc[1] / acc[3] + 0.5f);
            uint8_t b = (uint8_t)(std::min)(255.0f, acc[2] / acc[3] + 0.5f);
            uint8_t idx = this->hd_quant[((r >> 3) * 32 + (g >> 3)) * 32 + (b >> 3)];
            entry.pixels[(size_t)Y * tw + X] = idx;
            Texel &t = entry.truecolor[(size_t)Y * tw + X];
            t.r = r; t.g = g; t.b = b; t.a = (uint8_t)(idx + 1);
        }
    }
}
