/**
 * @file ppu.c
 * @brief GameBoy PPU (Pixel Processing Unit) implementation
 */

#include "ppu.h"
#include "gbrt.h"
#include "gbrt_debug.h"
#include "hwtrace.h"
#include <string.h>
#include <stdio.h>

/* ============================================================================
 * Default Color Palette (DMG green shades)
 * ========================================================================== */

const uint32_t dmg_palette[4] = {
    0xFFE0F8D0,  /* Lightest (white) - RGBA */
    0xFF88C070,  /* Light */
    0xFF346856,  /* Dark */
    0xFF081820,  /* Darkest (black) */
};

/**
 * @brief Convert CGB RGB555 to ARGB8888
 */
static inline uint32_t rgb555_to_argb(uint16_t rgb555) {
    uint8_t r5 = rgb555 & 0x1F;
    uint8_t g5 = (rgb555 >> 5) & 0x1F;
    uint8_t b5 = (rgb555 >> 10) & 0x1F;
    /* Scale 5-bit to 8-bit: (x << 3) | (x >> 2) */
    uint8_t r = (r5 << 3) | (r5 >> 2);
    uint8_t g = (g5 << 3) | (g5 >> 2);
    uint8_t b = (b5 << 3) | (b5 >> 2);
    return 0xFF000000 | (r << 16) | (g << 8) | b;
}

/**
 * @brief Get a color from CGB palette RAM
 */
static inline uint32_t cgb_palette_color(const uint8_t* palette_ram, uint8_t palette_num, uint8_t color_idx) {
    int offset = palette_num * 8 + color_idx * 2;
    uint16_t rgb555 = palette_ram[offset] | (palette_ram[offset + 1] << 8);
    return rgb555_to_argb(rgb555);
}

/* ============================================================================
 * PPU Initialization
 * ========================================================================== */

void ppu_init(GBPPU* ppu) {
    memset(ppu, 0, sizeof(GBPPU));
    ppu_reset(ppu);
    DBG_PPU("PPU initialized");
}

void ppu_reset(GBPPU* ppu) {
    ppu->sprite_list_height=0;
    /* LCD Registers - post-bootrom state */
    ppu->lcdc = 0x91;  /* LCD on, BG on, tiles at 0x8000 */
    ppu->stat = 0x00;
    ppu->scy = 0;
    ppu->scx = 0;
    ppu->ly = 0;
    ppu->lyc = 0;
    ppu->dma = 0;
    ppu->bgp = 0xFC;   /* 11 11 11 00 */
    ppu->obp0 = 0x00;  /* CGB post-bootrom value */
    ppu->obp1 = 0x00;  /* CGB post-bootrom value */
    ppu->wy = 0;
    ppu->wx = 0;

    /* CGB palette registers */
    ppu->bcps = 0;
    ppu->ocps = 0;
    memset(ppu->bg_palette_ram, 0xFF, sizeof(ppu->bg_palette_ram));
    memset(ppu->obj_palette_ram, 0xFF, sizeof(ppu->obj_palette_ram));
    for(int i=0;i<32;i++)ppu->bg_rgb[i]=ppu->obj_rgb[i]=0xffffffffu;

    /* HDMA state */
    ppu->hdma_src = 0;
    ppu->hdma_dst = 0;
    ppu->hdma_len = 0xFF;
    ppu->hdma_active = false;

    /* CGB mode - will be set by context init */
    ppu->cgb_mode = true;  /* Default to CGB since we set A=0x11 */

    /* Internal state - start in VBlank mode at LY=144 to match SameBoy's
     * post-bootrom state (STAT=0x01 = VBlank). The first gb_run_frame will
     * complete the VBlank period, render a full frame (LY 0-143), then
     * trigger frame_done at the next VBlank. This ensures frame 0 is a
     * complete visible frame, matching SameBoy's tracing. */
    ppu->mode = PPU_MODE_VBLANK;
    ppu->mode_cycles = 0;
    ppu->ly = 144;
    ppu->window_line = 0;
    ppu->window_triggered = false;
    ppu->frame_ready = false;

    /* Clear framebuffers */
    memset(ppu->framebuffer, 0, sizeof(ppu->framebuffer));
#ifndef GB_INDEXED_DMG
    for (int i = 0; i < GB_FRAMEBUFFER_SIZE; i++) {
        ppu->rgb_framebuffer[i] = dmg_palette[0];
    }
#endif

    DBG_PPU("PPU reset - LCDC=0x%02X, BGP=0x%02X, mode=%s, CGB=%d",
            ppu->lcdc, ppu->bgp, ppu_mode_name(ppu->mode), ppu->cgb_mode);
}

/* ============================================================================
 * Tile Fetching
 * ========================================================================== */

/**
 * @brief Get tile data address for a tile index
 */
static uint16_t get_tile_data_addr(GBPPU* ppu, uint8_t tile_idx, bool is_obj) {
    if (is_obj || (ppu->lcdc & LCDC_TILE_DATA)) {
        /* 8000 addressing mode - unsigned indexing */
        return 0x8000 + (tile_idx * 16);
    } else {
        /* 8800 addressing mode - signed indexing from 0x9000 */
        return 0x9000 + ((int8_t)tile_idx * 16);
    }
}

/**
 * @brief Get tile map address
 */
static uint16_t get_bg_tilemap_addr(GBPPU* ppu) {
    return (ppu->lcdc & LCDC_BG_TILEMAP) ? 0x9C00 : 0x9800;
}

static uint16_t get_window_tilemap_addr(GBPPU* ppu) {
    return (ppu->lcdc & LCDC_WINDOW_TILEMAP) ? 0x9C00 : 0x9800;
}

/**
 * @brief Read a byte from a specific VRAM bank (CGB)
 */
static uint8_t vram_read_bank(GBContext* ctx, uint16_t addr, uint8_t bank) {
    if (addr >= 0x8000 && addr <= 0x9FFF) {
        return ctx->vram[(bank * 0x2000) + (addr - 0x8000)];
    }
    return 0xFF;
}

/* ============================================================================
 * Scanline Rendering
 * ========================================================================== */

/**
 * @brief Apply palette to a 2-bit color value
 */
static uint8_t apply_palette(uint8_t color, uint8_t palette) {
    return (palette >> (color * 2)) & 0x03;
}

/**
 * @brief Render background/window for current scanline (DMG + CGB)
 */
#ifdef SML_PPU_TEST
static void render_bg_scanline(GBPPU* ppu, GBContext* ctx, uint8_t* bg_prio) {
    uint8_t scanline = ppu->ly;

    if (!(ppu->lcdc & LCDC_LCD_ENABLE)) {
        memset(&ppu->framebuffer[scanline * GB_SCREEN_WIDTH], 0, GB_SCREEN_WIDTH);
        if (bg_prio) memset(bg_prio, 0, GB_SCREEN_WIDTH);
        return;
    }

    bool bg_enable = ppu->cgb_mode ? true : (ppu->lcdc & LCDC_BG_ENABLE);
    bool window_enable = (ppu->lcdc & LCDC_WINDOW_ENABLE) && (ppu->wx <= 166) && (ppu->wy <= scanline);
    if (!ppu->cgb_mode) window_enable = window_enable && (ppu->lcdc & LCDC_BG_ENABLE);

    if (window_enable && !ppu->window_triggered) {
        ppu->window_triggered = true;
    }

    int fb_base = scanline * GB_SCREEN_WIDTH;

    for (int x = 0; x < GB_SCREEN_WIDTH; x++) {
        uint8_t color = 0;
        uint8_t cgb_palette = 0;
        bool bg_priority = false;

        bool in_window = window_enable && (x >= (ppu->wx - 7));

        int map_x, map_y;
        uint16_t tilemap_addr;

        if (in_window) {
            map_x = x - (ppu->wx - 7);
            map_y = ppu->window_line;
            tilemap_addr = get_window_tilemap_addr(ppu);
        } else if (bg_enable) {
            map_x = (x + ppu->scx) & 0xFF;
            map_y = (scanline + ppu->scy) & 0xFF;
            tilemap_addr = get_bg_tilemap_addr(ppu);
        } else {
            /* BG disabled (DMG only) */
            ppu->framebuffer[fb_base + x] = 0;
            if (ppu->cgb_mode) {
                ppu->rgb_framebuffer[fb_base + x] = ppu->bg_rgb[0];
            }
            if (bg_prio) bg_prio[x] = 0;
            continue;
        }

        uint8_t tile_col = map_x / 8;
        uint8_t tile_row = map_y / 8;
        uint16_t map_offset = tilemap_addr + tile_row * 32 + tile_col;

        /* Read tile index from VRAM bank 0 */
        uint8_t tile_idx = vram_read_bank(ctx, map_offset, 0);

        /* CGB: read attributes from VRAM bank 1 */
        uint8_t attrs = 0;
        uint8_t tile_vram_bank = 0;
        bool flip_x = false, flip_y = false;

        if (ppu->cgb_mode) {
            attrs = vram_read_bank(ctx, map_offset, 1);
            cgb_palette = attrs & BG_ATTR_PALETTE;
            tile_vram_bank = (attrs & BG_ATTR_VRAM_BANK) ? 1 : 0;
            flip_x = (attrs & BG_ATTR_FLIP_X) != 0;
            flip_y = (attrs & BG_ATTR_FLIP_Y) != 0;
            bg_priority = (attrs & BG_ATTR_PRIORITY) != 0;
        }

        /* Get pixel from tile */
        uint16_t tile_addr = get_tile_data_addr(ppu, tile_idx, false);
        uint8_t pixel_y = map_y % 8;
        uint8_t pixel_x = map_x % 8;

        if (flip_y) pixel_y = 7 - pixel_y;
        if (flip_x) pixel_x = 7 - pixel_x;

        uint8_t lo = vram_read_bank(ctx, tile_addr + pixel_y * 2, tile_vram_bank);
        uint8_t hi = vram_read_bank(ctx, tile_addr + pixel_y * 2 + 1, tile_vram_bank);

        uint8_t bit = 7 - pixel_x;
        color = ((lo >> bit) & 1) | (((hi >> bit) & 1) << 1);

        if (ppu->cgb_mode) {
            /* CGB: store raw color for priority, write RGB directly */
            ppu->framebuffer[fb_base + x] = color;
            ppu->rgb_framebuffer[fb_base + x] = ppu->bg_rgb[cgb_palette*4+color];
        } else {
            /* DMG: apply palette */
            ppu->framebuffer[fb_base + x] = apply_palette(color, ppu->bgp);
        }
        if (bg_prio) bg_prio[x] = bg_priority ? (color | 0x80) : color;
    }

    if (ppu->window_triggered && window_enable) {
        ppu->window_line++;
    }
}

#endif

static uint8_t reverse_bits(uint8_t value) {
    static const uint8_t reversed_nibble[16] = {
        0, 8, 4, 12, 2, 10, 6, 14, 1, 9, 5, 13, 3, 11, 7, 15
    };
    return (reversed_nibble[value & 15] << 4) | reversed_nibble[value >> 4];
}

static void draw_dmg_sprite_row(uint8_t *pixels, const uint8_t *bg_prio,
                                int x, const uint8_t *planes, uint8_t flags, uint8_t palette) {
    uint8_t low = planes[0], high = planes[1];
    if (!(low | high)) return;
    if (flags & OAM_FLIP_X) {
        low = reverse_bits(low);
        high = reverse_bits(high);
    }
    int first = x < 0 ? -x : 0;
    int end = x + 8 > GB_SCREEN_WIDTH ? GB_SCREEN_WIDTH - x : 8;
    for (int px = first; px < end; ++px) {
        int bit = 7 - px;
        unsigned color = ((low >> bit) & 1) | (((high >> bit) & 1) << 1);
        int screen_x = x + px;
        if (!color || ((flags & OAM_PRIORITY) && (bg_prio[screen_x] & 3))) continue;
        pixels[screen_x] = apply_palette(color, palette);
    }
}

/* The current renderer selects the first ten sprites in OAM order by Y. */
static void rebuild_sprite_lists(GBPPU *ppu, const GBContext *ctx, unsigned height) {
    memset(ppu->sprite_counts,0,sizeof ppu->sprite_counts);
    for (unsigned i=0;i<40;i++) {
        int first=(int)ctx->oam[i*4]-16, last=first+(int)height;
        if(first<0)first=0;
        if(last>144)last=144;
        for(int y=first;y<last;y++) {
            unsigned n=ppu->sprite_counts[y];
            if(n<10){ppu->sprite_indices[y][n]=i;ppu->sprite_counts[y]=n+1;}
        }
    }
    ppu->sprite_list_height=height;
}
static void render_sprites_scanline(GBPPU* ppu, GBContext* ctx, const uint8_t* bg_prio, bool reference) {
    if (!(ppu->lcdc & LCDC_OBJ_ENABLE)) return;
    uint8_t scanline=ppu->ly;
    uint8_t sprite_height=(ppu->lcdc & LCDC_OBJ_SIZE)?16:8;
    int fb_base=scanline*GB_SCREEN_WIDTH;
    uint8_t *pixels=ppu->framebuffer+fb_base;
    int sprite_count=0;
    uint8_t original[10];
    const uint8_t *sprites;
#ifdef SML_PPU_TEST
    if(reference){
        for(unsigned i=0;i<40 && sprite_count<10;i++)
            if((unsigned)(scanline-((int)ctx->oam[i*4]-16))<sprite_height)original[sprite_count++]=i;
        sprites=original;
    }else
#endif
    {
        if(ppu->sprite_list_height!=sprite_height)rebuild_sprite_lists(ppu,ctx,sprite_height);
        sprite_count=ppu->sprite_counts[scanline]; sprites=ppu->sprite_indices[scanline];
    }
    if (!sprite_count) return;
    /* CGB resolves sprite priority before background priority. */
    uint8_t claimed[GB_SCREEN_WIDTH];
    if (ppu->cgb_mode) memset(claimed, 0, sizeof claimed);
    for (int k = 0; k < sprite_count; k++) {
        int i = ppu->cgb_mode ? k : sprite_count - 1 - k;
        OAMEntry* sprite = (OAMEntry*)(ctx->oam + sprites[i] * 4);
        int sprite_y = sprite->y - 16;
        int sprite_x = sprite->x - 8;
        if (sprite_x <= -8 || sprite_x >= GB_SCREEN_WIDTH) continue;

        uint8_t tile_idx = sprite->tile;
        if (sprite_height == 16) {
            tile_idx &= 0xFE;
        }

        int line = scanline - sprite_y;
        if (sprite->flags & OAM_FLIP_Y) {
            line = sprite_height - 1 - line;
        }

        unsigned row = tile_idx * 16 + line * 2;
        if (!ppu->cgb_mode) {
            uint8_t palette = (sprite->flags & OAM_PALETTE) ? ppu->obp1 : ppu->obp0;
            draw_dmg_sprite_row(pixels, bg_prio, sprite_x, ctx->vram + row,
                                sprite->flags, palette);
            continue;
        }

        uint8_t tile_bank = (sprite->flags & OAM_CGB_BANK) ? 1 : 0;
        uint16_t tile_addr = 0x8000 + row;
        uint8_t lo = vram_read_bank(ctx, tile_addr, tile_bank);
        uint8_t hi = vram_read_bank(ctx, tile_addr + 1, tile_bank);

        bool behind_bg = (sprite->flags & OAM_PRIORITY);

        for (int px = 0; px < 8; px++) {
            int screen_x = sprite_x + px;
            if (screen_x < 0 || screen_x >= GB_SCREEN_WIDTH) continue;

            int bit_pos = (sprite->flags & OAM_FLIP_X) ? px : (7 - px);
            uint8_t color = ((lo >> bit_pos) & 1) | (((hi >> bit_pos) & 1) << 1);

            if (color == 0 || claimed[screen_x]) continue;  /* Transparent or higher priority OBJ */
            claimed[screen_x] = 1;

            /* Priority check */
            uint8_t bg_raw = bg_prio ? bg_prio[screen_x] : 0;
            /* CGB priority applies only when LCDC bit 0 is set. */
            if ((ppu->lcdc & LCDC_BG_ENABLE) && (behind_bg || (bg_raw & 0x80)) && (bg_raw & 3)) continue;
            uint8_t obj_palette = sprite->flags & OAM_CGB_PALETTE;
            pixels[screen_x] = color;
            ppu->rgb_framebuffer[fb_base + screen_x] = ppu->obj_rgb[obj_palette*4+color];
        }
    }
}

/* Four pixels per lookup. Only the current DMG background palette is needed. */
static uint8_t tile_raw[256][4], tile_shades[256][4];
static int cached_palette = -1;

static void prepare_tile_palette(uint8_t palette) {
    if (palette == cached_palette) return;
    for (unsigned planes = 0; planes < 256; ++planes) {
        for (unsigned x = 0; x < 4; ++x) {
            unsigned shift = 3 - x;
            unsigned color = ((planes >> shift) & 1) |
                             (((planes >> (4 + shift)) & 1) << 1);
            tile_raw[planes][x] = color;
            tile_shades[planes][x] = apply_palette(color, palette);
        }
    }
    cached_palette = palette;
}

static void draw_dmg_span(GBPPU *ppu, GBContext *ctx, uint8_t *out, uint8_t *prio,
                          unsigned length, unsigned map_x, unsigned map_y, uint16_t map) {
    const uint8_t *row = ctx->vram + (map - 0x8000) + (map_y >> 3) * 32;
    const bool unsigned_tiles = (ppu->lcdc & LCDC_TILE_DATA) != 0;
    const uint8_t *planes = ctx->vram + (unsigned_tiles ? 0 : 0x1000) + (map_y & 7) * 2;
    unsigned offset = map_x & 7, col = (map_x >> 3) & 31;
    /* Partial leading/trailing tiles preserve arbitrary scroll and WX. */
    if (offset && length) {
        int tile = unsigned_tiles ? row[col] : (int8_t)row[col];
        const uint8_t *data = planes + tile * 16;
        unsigned count = 8 - offset;
        if (count > length) count = length;
        length -= count;
        for (unsigned i=0; i<count; ++i) {
            unsigned bit = 7 - offset - i;
            unsigned color = ((data[0] >> bit) & 1) | (((data[1] >> bit) & 1) << 1);
            *prio++ = color; *out++ = apply_palette(color, ppu->bgp);
        }
        col = (col + 1) & 31;
    }
    while (length >= 8) {
        int tile = unsigned_tiles ? row[col] : (int8_t)row[col];
        const uint8_t *data = planes + tile * 16;
        unsigned low = data[0], high = data[1];
        unsigned a = (high & 0xf0) | (low >> 4);
        unsigned b = ((high & 15) << 4) | (low & 15);
        __builtin_memcpy(out, tile_shades[a], 4); __builtin_memcpy(out + 4, tile_shades[b], 4);
        __builtin_memcpy(prio, tile_raw[a], 4); __builtin_memcpy(prio + 4, tile_raw[b], 4);
        col = (col + 1) & 31; length -= 8; out += 8; prio += 8;
    }
    if (length) {
        int tile = unsigned_tiles ? row[col] : (int8_t)row[col];
        const uint8_t *data = planes + tile * 16;
        for (unsigned i=0; i<length; ++i) {
            unsigned bit = 7 - i;
            unsigned color = ((data[0] >> bit) & 1) | (((data[1] >> bit) & 1) << 1);
            *prio++ = color; *out++ = apply_palette(color, ppu->bgp);
        }
    }
}

/* Four source bits expanded into byte-sized palette indices. */
static const uint32_t expand4[16] = {
    0x00000000u, 0x01000000u, 0x00010000u, 0x01010000u, 0x00000100u, 0x01000100u, 0x00010100u, 0x01010100u, 0x00000001u, 0x01000001u, 0x00010001u, 0x01010001u, 0x00000101u, 0x01000101u, 0x00010101u, 0x01010101u
};
static inline void cgb_four(uint8_t *out, uint32_t *rgb, uint8_t *prio,
                            const uint32_t *palette, unsigned lo, unsigned hi, unsigned priority) {
    uint32_t packed = expand4[lo] | (expand4[hi] << 1);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    __builtin_memcpy(out, &packed, 4);
    uint32_t priorities = packed | (priority * 0x01010101u);
    __builtin_memcpy(prio, &priorities, 4);
#else
    for (unsigned i=0; i<4; ++i) { out[i]=(packed>>(i*8))&3; prio[i]=out[i]|priority; }
#endif
    rgb[0]=palette[packed&3]; rgb[1]=palette[(packed>>8)&3];
    rgb[2]=palette[(packed>>16)&3]; rgb[3]=palette[packed>>24];
}

/* CGB tile spans: fetch each tile row and its attributes once per span.
 * The BG wraps at 256 pixels; the window can start inside its first tile. */
static void draw_cgb_span(GBPPU *ppu, GBContext *ctx, uint8_t *out, uint32_t *rgb,
                          uint8_t *prio, unsigned length, unsigned map_x,
                          unsigned map_y, uint16_t map) {
    const uint8_t *row = ctx->vram + (map - 0x8000) + (map_y >> 3) * 32;
    while (length) {
        unsigned col = (map_x >> 3) & 31;
        uint8_t tile = row[col], attrs = row[0x2000 + col];
        unsigned y = map_y & 7;
        if (attrs & BG_ATTR_FLIP_Y) y = 7 - y;
        unsigned address = get_tile_data_addr(ppu, tile, false) - 0x8000 + y * 2;
        if (attrs & BG_ATTR_VRAM_BANK) address += 0x2000;
        uint8_t low = ctx->vram[address], high = ctx->vram[address + 1];
        const uint32_t *palette = ppu->bg_rgb + (attrs & BG_ATTR_PALETTE) * 4;
        unsigned priority = attrs & BG_ATTR_PRIORITY;
        if (!(map_x & 7) && length >= 8) {
            if (attrs & BG_ATTR_FLIP_X) { low=reverse_bits(low); high=reverse_bits(high); }
            cgb_four(out,rgb,prio,palette,low>>4,high>>4,priority);
            cgb_four(out+4,rgb+4,prio+4,palette,low&15,high&15,priority);
            out+=8; rgb+=8; prio+=8; length-=8; map_x+=8;
            continue;
        }
        unsigned count = 8 - (map_x & 7);
        if (count > length) count = length;
        length -= count;
        unsigned bit = map_x & 7;
        if (!(attrs & BG_ATTR_FLIP_X)) bit = 7 - bit;
        int step = (attrs & BG_ATTR_FLIP_X) ? 1 : -1;
        map_x += count;
        while (count--) {
            unsigned color = ((low >> bit) & 1) | (((high >> bit) & 1) << 1);
            *out++ = color;
            *rgb++ = palette[color];
            *prio++ = color | priority;
            bit += step;
        }
    }
}

static void draw_cgb_background(GBPPU *ppu, GBContext *ctx, uint8_t *prio) {
    unsigned base = ppu->ly * GB_SCREEN_WIDTH;
    uint8_t *out = ppu->framebuffer + base;
    uint32_t *rgb = ppu->rgb_framebuffer + base;
    if (!(ppu->lcdc & LCDC_LCD_ENABLE)) {
        memset(out, 0, GB_SCREEN_WIDTH);
        memset(prio, 0, GB_SCREEN_WIDTH);
        return;
    }
    bool window = (ppu->lcdc & LCDC_WINDOW_ENABLE) && ppu->wx <= 166 && ppu->wy <= ppu->ly;
    int split = window ? (ppu->wx < 7 ? 0 : ppu->wx - 7) : GB_SCREEN_WIDTH;
    draw_cgb_span(ppu, ctx, out, rgb, prio, split, ppu->scx,
                  (ppu->ly + ppu->scy) & 255, get_bg_tilemap_addr(ppu));
    if (window) {
        ppu->window_triggered = true;
        draw_cgb_span(ppu, ctx, out + split, rgb + split, prio + split, GB_SCREEN_WIDTH - split,
                      split + 7 - ppu->wx, ppu->window_line++, get_window_tilemap_addr(ppu));
    }
}

#ifdef SML_PPU_TEST
void ppu_test_reference_scanline(GBPPU *ppu, GBContext *ctx) {
    uint8_t prio[GB_SCREEN_WIDTH];
    render_bg_scanline(ppu, ctx, prio);
    render_sprites_scanline(ppu, ctx, prio, true);
}
#endif

static void draw_dmg_background(GBPPU *ppu, GBContext *ctx, uint8_t *prio) {
    uint8_t *out = &ppu->framebuffer[ppu->ly * GB_SCREEN_WIDTH];
    if (!(ppu->lcdc & LCDC_BG_ENABLE)) {
        memset(out, 0, GB_SCREEN_WIDTH);
        memset(prio, 0, GB_SCREEN_WIDTH);
        return;
    }
    prepare_tile_palette(ppu->bgp);
    int split = GB_SCREEN_WIDTH;
    bool window = (ppu->lcdc & LCDC_WINDOW_ENABLE) && ppu->wx <= 166 && ppu->wy <= ppu->ly;
    if (window) split = ppu->wx < 7 ? 0 : ppu->wx - 7;
    draw_dmg_span(ppu, ctx, out, prio, split, ppu->scx,
                  (ppu->ly + ppu->scy) & 255, get_bg_tilemap_addr(ppu));
    if (window) {
        ppu->window_triggered = true;
        draw_dmg_span(ppu, ctx, out + split, prio + split, GB_SCREEN_WIDTH - split,
                      split + 7 - ppu->wx, ppu->window_line++, get_window_tilemap_addr(ppu));
    }
}

#ifdef SML_PPU_TEST
static void draw_dmg_span_reference(GBPPU *ppu, GBContext *ctx, uint8_t *out, uint8_t *prio,
                          unsigned length, unsigned map_x, unsigned map_y, uint16_t map) {
    const uint8_t *row = ctx->vram + (map - 0x8000) + (map_y >> 3) * 32;
    while (length) {
        uint8_t tile = row[(map_x >> 3) & 31];
        uint16_t address = get_tile_data_addr(ppu, tile, false) - 0x8000 + (map_y & 7) * 2;
        uint8_t low = ctx->vram[address], high = ctx->vram[address + 1];
        if ((map_x & 7) == 0 && length >= 8) {
            unsigned a = (high & 0xf0) | (low >> 4);
            unsigned b = ((high & 15) << 4) | (low & 15);
            memcpy(out, tile_shades[a], 4); memcpy(out + 4, tile_shades[b], 4);
            memcpy(prio, tile_raw[a], 4); memcpy(prio + 4, tile_raw[b], 4);
            map_x += 8; length -= 8; out += 8; prio += 8;
        } else {
            unsigned count = 8 - (map_x & 7);
            if (count > length) count = length;
            length -= count;
            while (count--) {
                unsigned bit = 7 - (map_x++ & 7);
                unsigned color = ((low >> bit) & 1) | (((high >> bit) & 1) << 1);
                *prio++ = color;
                *out++ = apply_palette(color, ppu->bgp);
            }
        }
    }
}

static void draw_dmg_background_reference(GBPPU *ppu, GBContext *ctx, uint8_t *prio) {
    uint8_t *out = &ppu->framebuffer[ppu->ly * GB_SCREEN_WIDTH];
    if (!(ppu->lcdc & LCDC_BG_ENABLE)) {
        memset(out, 0, GB_SCREEN_WIDTH);
        memset(prio, 0, GB_SCREEN_WIDTH);
        return;
    }
    prepare_tile_palette(ppu->bgp);
    int split = GB_SCREEN_WIDTH;
    bool window = (ppu->lcdc & LCDC_WINDOW_ENABLE) && ppu->wx <= 166 && ppu->wy <= ppu->ly;
    if (window) split = ppu->wx < 7 ? 0 : ppu->wx - 7;
    draw_dmg_span_reference(ppu, ctx, out, prio, split, ppu->scx,
                  (ppu->ly + ppu->scy) & 255, get_bg_tilemap_addr(ppu));
    if (window) {
        ppu->window_triggered = true;
        draw_dmg_span_reference(ppu, ctx, out + split, prio + split, GB_SCREEN_WIDTH - split,
                      split + 7 - ppu->wx, ppu->window_line++, get_window_tilemap_addr(ppu));
    }
}

void ppu_test_dmg_reference_scanline(GBPPU *ppu, GBContext *ctx) {
    uint8_t prio[GB_SCREEN_WIDTH];
    draw_dmg_background_reference(ppu, ctx, prio);
    render_sprites_scanline(ppu, ctx, prio, true);
}
#endif

void ppu_render_scanline(GBPPU* ppu, GBContext* ctx) {
    uint8_t bg_prio[GB_SCREEN_WIDTH];
    if (ppu->cgb_mode) draw_cgb_background(ppu, ctx, bg_prio);
    else draw_dmg_background(ppu, ctx, bg_prio);
    render_sprites_scanline(ppu, ctx, bg_prio, false);
}

#ifndef GB_INDEXED_DMG
/**
 * @brief Convert framebuffer to RGB (DMG only; CGB writes RGB directly)
 */
static void convert_to_rgb(GBPPU* ppu) {
    if (ppu->cgb_mode) {
        /* CGB: rgb_framebuffer is already populated during scanline rendering */
        return;
    }

    for (int i = 0; i < GB_FRAMEBUFFER_SIZE; i++) {
        ppu->rgb_framebuffer[i] = dmg_palette[ppu->framebuffer[i] & 0x03];
    }
}
#endif

/* ============================================================================
 * PPU Mode State Machine
 * ========================================================================== */

/**
 * @brief Update STAT register mode bits
 */
static void update_stat(GBPPU* ppu, GBContext* ctx) {
    ppu->stat = (ppu->stat & ~STAT_MODE_MASK) | ppu->mode;
    
    /* Update LY=LYC flag */
    if (ppu->ly == ppu->lyc) {
        ppu->stat |= STAT_LYC_MATCH;
    } else {
        ppu->stat &= ~STAT_LYC_MATCH;
    }
    
    /* Write back to I/O */
    ctx->io[0x41] = ppu->stat;
    ctx->io[0x44] = ppu->ly;
}

/**
 * @brief Request LCD STAT interrupt if conditions met
 */
static void check_stat_interrupt(GBPPU* ppu, GBContext* ctx) {
    bool current_state = false;
    
    if ((ppu->stat & STAT_HBLANK_INT) && ppu->mode == PPU_MODE_HBLANK) {
        current_state = true;
    }
    if ((ppu->stat & STAT_VBLANK_INT) && ppu->mode == PPU_MODE_VBLANK) {
        current_state = true;
    }
    if ((ppu->stat & STAT_OAM_INT) && ppu->mode == PPU_MODE_OAM) {
        current_state = true;
    }
    if ((ppu->stat & STAT_LYC_INT) && (ppu->stat & STAT_LYC_MATCH)) {
        current_state = true;
    }
    
    /* Edge detection: only fire on rising edge */
    if (current_state && !ppu->stat_irq_state) {
        /* Request LCD STAT interrupt (IF bit 1) */
        ctx->io[0x0F] |= 0x02;
    }
    
    ppu->stat_irq_state = current_state;
}



void ppu_tick(GBPPU* ppu, GBContext* ctx, uint32_t cycles) {
    if (!(ppu->lcdc & LCDC_LCD_ENABLE)) {
        return;  /* LCD disabled */
    }
    
    ppu->mode_cycles += cycles;
    
    switch (ppu->mode) {
        case PPU_MODE_OAM:
            if (ppu->mode_cycles >= CYCLES_OAM_SCAN) {
                ppu->mode_cycles -= CYCLES_OAM_SCAN;
                ppu->mode = PPU_MODE_DRAW;
                update_stat(ppu, ctx);
            }
            break;
            
        case PPU_MODE_DRAW:
            if (ppu->mode_cycles >= CYCLES_PIXEL_DRAW) {
                ppu->mode_cycles -= CYCLES_PIXEL_DRAW;
                
                /* Render the scanline */
                if (!ppu->skip_pixels)
                    ppu_render_scanline(ppu, ctx);
                
                ppu->mode = PPU_MODE_HBLANK;

                /* CGB HDMA: transfer 16 bytes per HBlank */
                if (ppu->hdma_active) {
                    uint16_t src = ppu->hdma_src;
                    uint16_t dst = 0x8000 | ppu->hdma_dst;
                    for (int i = 0; i < 16; i++) {
                        uint8_t byte = gb_read8(ctx, src + i);
                        ctx->vram[(ctx->vram_bank * 0x2000) + ((dst + i) & 0x1FFF)] = byte;
                    }
                    ppu->hdma_src += 16;
                    ppu->hdma_dst = (ppu->hdma_dst + 16) & 0x1FFF;
                    if (ppu->hdma_len == 0) {
                        ppu->hdma_active = false;
                        ppu->hdma_len = 0xFF;
                    } else {
                        ppu->hdma_len--;
                    }
                }

                update_stat(ppu, ctx);

                /* Hardware trace: dump after STAT updated (HBlank mode), matches SameBoy lcd_line_callback */
                hwtrace_scanline(ctx, ppu->ly);

                check_stat_interrupt(ppu, ctx);
            }
            break;

        case PPU_MODE_HBLANK:
            if (ppu->mode_cycles >= CYCLES_HBLANK) {
                ppu->mode_cycles -= CYCLES_HBLANK;
                ppu->ly++;
                
                if (ppu->ly >= VISIBLE_SCANLINES) {
                    /* Enter VBlank */
                    ppu->mode = PPU_MODE_VBLANK;
                    
                    /* Convert framebuffer to RGB - only if not already ready */
                    if (!ppu->frame_ready) {
#ifndef GB_INDEXED_DMG
                        if (!ppu->skip_pixels) convert_to_rgb(ppu);
#endif
                        ppu->frame_ready = true;
                        ctx->frame_done = 1;
                    }
                    
                    /* Hardware trace: VBlank state dump */
                    hwtrace_vblank(ctx);

                    /* Request VBlank interrupt (IF bit 0) */
                    ctx->io[0x0F] |= 0x01;
                } else {
                    ppu->mode = PPU_MODE_OAM;
                }
                
                update_stat(ppu, ctx);
                check_stat_interrupt(ppu, ctx);
            }
            break;
            
        case PPU_MODE_VBLANK:
            if (ppu->mode_cycles >= CYCLES_SCANLINE) {
                ppu->mode_cycles -= CYCLES_SCANLINE;
                ppu->ly++;
                
                if (ppu->ly >= TOTAL_SCANLINES) {
                    /* Frame complete - start new frame */
                    ppu->ly = 0;
                    ppu->window_line = 0;
                    ppu->window_triggered = false;
                    ppu->mode = PPU_MODE_OAM;
                }
                
                update_stat(ppu, ctx);
                check_stat_interrupt(ppu, ctx);
            }
            break;
    }
}

/* ============================================================================
 * Register Access
 * ========================================================================== */

uint8_t ppu_read_register(GBPPU* ppu, uint16_t addr) {
    switch (addr) {
        case 0xFF40: return ppu->lcdc;
        case 0xFF41: return ppu->stat | 0x80;
        case 0xFF42: return ppu->scy;
        case 0xFF43: return ppu->scx;
        case 0xFF44: return ppu->ly;
        case 0xFF45: return ppu->lyc;
        case 0xFF46: return ppu->dma;
        case 0xFF47: return ppu->bgp;
        case 0xFF48: return ppu->obp0;
        case 0xFF49: return ppu->obp1;
        case 0xFF4A: return ppu->wy;
        case 0xFF4B: return ppu->wx;
        /* CGB palette registers */
        case 0xFF68: return ppu->bcps;
        case 0xFF69: return ppu->bg_palette_ram[ppu->bcps & 0x3F];
        case 0xFF6A: return ppu->ocps;
        case 0xFF6B: return ppu->obj_palette_ram[ppu->ocps & 0x3F];
        default: return 0xFF;
    }
}

void ppu_write_register(GBPPU* ppu, GBContext* ctx, uint16_t addr, uint8_t value) {
#ifdef GB_DEBUG_REGS
    static unsigned ppu_write_count;
    ++ppu_write_count;
    
    /* Only log first 100 and special values */
    if (ppu_write_count <= 100 || (addr == 0xFF40 && (value == 0x91 || value == 0x00))) {
        DBG_REGS("PPU write #%u: addr=0x%04X value=0x%02X (A=0x%02X)",
                 ppu_write_count, addr, value, ctx->a);
    }
#endif
    
    switch (addr) {
        case 0xFF40:
            DBG_REGS("LCDC: 0x%02X -> 0x%02X (LCD=%s, BG=%s, OBJ=%s)", 
                     ppu->lcdc, value,
                     (value & 0x80) ? "ON" : "OFF",
                     (value & 0x01) ? "ON" : "OFF", 
                     (value & 0x02) ? "ON" : "OFF");
            /* Check if LCD is being turned off */
            if ((ppu->lcdc & LCDC_LCD_ENABLE) && !(value & LCDC_LCD_ENABLE)) {
                /* LCD turned off - reset to line 0 */
                ppu->ly = 0;
                ppu->window_line = 0;
                ppu->window_triggered = false;
                ppu->mode = PPU_MODE_HBLANK; /* Mode 0 */
                ppu->mode_cycles = 0;
                ctx->io[0x44] = 0;
                /* With LCD off, STAT must expose mode 0 immediately. The DX
                 * palette loader polls STAT bit 1 and otherwise deadlocks. */
                update_stat(ppu, ctx);
                /* Clear frame ready to avoid stale frame rendering */
                ppu->frame_ready = false;
                DBG_REGS("LCD turned OFF - reset LY to 0");
            }
            ppu->lcdc = value;
            break;
        case 0xFF41:
            /* Bits 0-2 are read-only */
            ppu->stat = (ppu->stat & 0x07) | (value & 0x78);
            break;
        case 0xFF42: ppu->scy = value; break;
        case 0xFF43: ppu->scx = value; break;
        case 0xFF45: 
            ppu->lyc = value;
            /* Immediately check for LYC match */
            if (ppu->lcdc & LCDC_LCD_ENABLE) {
                update_stat(ppu, ctx);
                check_stat_interrupt(ppu, ctx);
            }
            break;
        case 0xFF46:
            /* OAM DMA transfer */
            DBG_REGS("DMA transfer from 0x%04X", (uint16_t)(value << 8));
            ppu->dma = value;
            {
                uint16_t src = value << 8;
                for (int i = 0; i < OAM_SIZE; i++) {
                    uint8_t next=gb_read8(ctx, src + i);
                    if(!(i&3) && ctx->oam[i]!=next)ppu->sprite_list_height=0;
                    ctx->oam[i]=next;
                }
            }
            break;
        case 0xFF47: 
            DBG_REGS("BGP palette: 0x%02X -> 0x%02X", ppu->bgp, value);
            ppu->bgp = value; 
            break;
        case 0xFF48: ppu->obp0 = value; break;
        case 0xFF49: ppu->obp1 = value; break;
        case 0xFF4A: ppu->wy = value; break;
        case 0xFF4B: ppu->wx = value; break;
        /* CGB palette registers */
        case 0xFF68: ppu->bcps = value; break;
        case 0xFF69: {
            uint8_t idx = ppu->bcps & 0x3F;
            ppu->bg_palette_ram[idx] = value;
            ppu->bg_rgb[idx>>1]=cgb_palette_color(ppu->bg_palette_ram,idx>>3,(idx>>1)&3);
            if (ppu->bcps & 0x80) { /* Auto-increment, bit 6 can overflow */
                ppu->bcps = 0x80 | (((ppu->bcps & 0x7F) + 1) & 0x7F);
            }
            break;
        }
        case 0xFF6A: ppu->ocps = value; break;
        case 0xFF6B: {
            uint8_t idx = ppu->ocps & 0x3F;
            ppu->obj_palette_ram[idx] = value;
            ppu->obj_rgb[idx>>1]=cgb_palette_color(ppu->obj_palette_ram,idx>>3,(idx>>1)&3);
            if (ppu->ocps & 0x80) { /* Auto-increment, bit 6 can overflow */
                ppu->ocps = 0x80 | (((ppu->ocps & 0x7F) + 1) & 0x7F);
            }
            break;
        }
    }
}

/* ============================================================================
 * Frame Handling
 * ========================================================================== */

bool ppu_frame_ready(GBPPU* ppu) {
    return ppu->frame_ready;
}

void ppu_clear_frame_ready(GBPPU* ppu) {
    ppu->frame_ready = false;
}

const uint32_t* ppu_get_framebuffer(GBPPU* ppu) {
    return ppu->rgb_framebuffer;
}
