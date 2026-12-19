/*
 * cdplat-splash : affiche l'écran d'attente sur /dev/fb0 pendant le démarrage.
 *
 * Choisit, parmi les PNG d'un dossier, celui dont la disposition (paysage ou
 * portrait), les proportions et la taille sont les plus proches de l'écran,
 * puis l'ajuste à l'écran sans le déformer. La console passe en mode graphique :
 * son texte ne repeint plus l'image, qui reste jusqu'à l'application.
 *
 * cdplat-splash [--dir D] [--wait SECONDES] [--rotation-file F] [--verbose]
 *
 * Essais sans écran : CDPLAT_IN3D_FB=<fichier>, CDPLAT_IN3D_FB_GEOMETRY=LxHxBITS
 */
#include <dirent.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/kd.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include "stb_image_resize2.h"

struct screen {
    int fd, real;
    int width, height, bytes, stride, xoffset, yoffset;
    size_t length;
    struct fb_bitfield red, green, blue;
    char id[17];
};

static int open_screen(struct screen *s, const char *path)
{
    struct fb_var_screeninfo var;
    struct fb_fix_screeninfo fix;
    const char *geometry = getenv("CDPLAT_IN3D_FB_GEOMETRY");
    int w, h, bits;

    s->fd = open(path, O_RDWR);
    if (s->fd < 0)
        return -1;
    s->real = ioctl(s->fd, FBIOGET_VSCREENINFO, &var) == 0 &&
              ioctl(s->fd, FBIOGET_FSCREENINFO, &fix) == 0;
    if (!s->real) {
        if (!geometry || sscanf(geometry, "%dx%dx%d", &w, &h, &bits) != 3 || w <= 0 || h <= 0)
            goto fail;
        memset(&var, 0, sizeof(var));
        var.xres = w;
        var.yres = h;
        var.bits_per_pixel = bits;
        var.red = (struct fb_bitfield){ bits == 16 ? 11 : 16, bits == 16 ? 5 : 8, 0 };
        var.green = (struct fb_bitfield){ bits == 16 ? 5 : 8, bits == 16 ? 6 : 8, 0 };
        var.blue = (struct fb_bitfield){ 0, bits == 16 ? 5 : 8, 0 };
        fix.line_length = w * bits / 8;
        fix.smem_len = fix.line_length * h;
        if (ftruncate(s->fd, fix.smem_len) != 0)
            goto fail;
    }
    if (var.bits_per_pixel != 16 && var.bits_per_pixel != 32)
        goto fail;
    memset(s->id, 0, sizeof(s->id));
    if (s->real)
        memcpy(s->id, fix.id, sizeof(fix.id));
    s->width = var.xres;
    s->height = var.yres;
    s->bytes = var.bits_per_pixel / 8;
    s->stride = fix.line_length;
    s->xoffset = var.xoffset;
    s->yoffset = var.yoffset;
    s->length = fix.smem_len;
    s->red = var.red;
    s->green = var.green;
    s->blue = var.blue;
    return 0;
fail:
    close(s->fd);
    return -1;
}

/* Image la mieux adaptée à un écran de w x h (vu après rotation) */
static int choose(const char *dir, int w, int h, char *best, size_t size)
{
    DIR *d = opendir(dir);
    struct dirent *entry;
    double best_score = 1e9;

    if (!d)
        return -1;
    while ((entry = readdir(d)) != NULL) {
        char path[512];
        const char *dot = strrchr(entry->d_name, '.');
        int iw, ih, n;
        double score, area;

        if (!dot || strcmp(dot, ".png") != 0)
            continue;
        snprintf(path, sizeof(path), "%s/%s", dir, entry->d_name);
        if (!stbi_info(path, &iw, &ih, &n))
            continue;
        area = log(((double)iw * ih) / ((double)w * h));
        /* agrandir rend flou : deux fois plus pénalisé que réduire */
        score = 4.0 * fabs(log(((double)iw / ih) / ((double)w / h))) + (area < 0 ? -2.0 * area : area);
        if ((ih > iw) != (h > w))
            score += 1000.0;    /* mauvaise disposition : seulement faute de mieux */
        if (score < best_score) {
            best_score = score;
            snprintf(best, size, "%s", path);
        }
    }
    closedir(d);
    return best_score < 1e9 ? 0 : -1;
}

static void put(const struct screen *s, uint8_t *map, int rotation, int w, int h,
                int x, int y, const uint8_t *rgb)
{
    static const int dither[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    const struct fb_bitfield *f[3] = { &s->red, &s->green, &s->blue };
    const int threshold = dither[y & 3][x & 3];
    uint32_t value = 0;
    int c, across;

    for (c = 0; c < 3; ++c) {
        int v = rgb[c] + ((threshold << (8 - f[c]->length)) / 16);
        if (v > 255)
            v = 255;
        value |= (uint32_t)(v >> (8 - f[c]->length)) << f[c]->offset;
    }
    /* même correspondance que style/sortie/framebuffer.cpp */
    if (rotation == 180) {
        x = w - 1 - x;
        y = h - 1 - y;
    } else if (rotation) {
        across = rotation == 90 ? h - 1 - y : y;
        y = rotation == 90 ? x : w - 1 - x;
        x = across;
    }
    memcpy(map + (size_t)(y + s->yoffset) * s->stride + (size_t)(x + s->xoffset) * s->bytes,
           &value, s->bytes);
}

/* Console en mode graphique, curseur masqué */
static void quiet_console(void)
{
    static const char *const names[] = { "/dev/tty0", "/dev/tty1" };
    static const char hide[] = "\033[?25l";
    unsigned i;

    for (i = 0; i < sizeof(names) / sizeof(names[0]); ++i) {
        int tty = open(names[i], O_RDWR | O_NOCTTY);
        if (tty < 0)
            continue;
        if (write(tty, hide, sizeof(hide) - 1) < 0) {
            /* le curseur reste visible */
        }
        ioctl(tty, KDSETMODE, KD_GRAPHICS);
        close(tty);
    }
}

int main(int argc, char **argv)
{
    const char *dir = "/usr/share/cdplat-splash";
    const char *device = getenv("CDPLAT_IN3D_FB");
    const char *rotation_file = NULL;
    int verbose = 0, wait = 0, rotation = 0, tries, i;
    int w, h, iw, ih, n, dw, dh, ox, oy, x, y;
    char path[512];
    struct screen s;
    uint8_t *map, *image, *scaled;
    FILE *file;

    for (i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--verbose"))
            verbose = 1;
        else if (!strcmp(argv[i], "--dir") && i + 1 < argc)
            dir = argv[++i];
        else if (!strcmp(argv[i], "--wait") && i + 1 < argc)
            wait = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--rotation-file") && i + 1 < argc)
            rotation_file = argv[++i];
    }
    if (!device || !*device)
        device = "/dev/fb0";

    /* l'écran apparaît quand le noyau a chargé son pilote */
    for (tries = 0; open_screen(&s, device) != 0; ++tries) {
        if (tries >= wait * 10) {
            if (verbose)
                fprintf(stderr, "cdplat-splash : %s indisponible\n", device);
            return 1;
        }
        usleep(100000);
    }

    /* angle choisi dans l'application */
    if (rotation_file && (file = fopen(rotation_file, "r")) != NULL) {
        if (fscanf(file, "%d", &rotation) != 1 || (rotation != 90 && rotation != 180 && rotation != 270))
            rotation = 0;
        fclose(file);
    }
    w = rotation == 90 || rotation == 270 ? s.height : s.width;
    h = rotation == 90 || rotation == 270 ? s.width : s.height;

    if (choose(dir, w, h, path, sizeof(path)) != 0 ||
        (image = stbi_load(path, &iw, &ih, &n, 3)) == NULL) {
        fprintf(stderr, "cdplat-splash : aucune image utilisable dans %s\n", dir);
        return 1;
    }

    /* ajustée à l'écran, proportions gardées, centrée */
    if ((long)iw * h >= (long)ih * w) {
        dw = w;
        dh = (int)((double)ih * w / iw + 0.5);
    } else {
        dh = h;
        dw = (int)((double)iw * h / ih + 0.5);
    }
    scaled = image;
    if (dw != iw || dh != ih) {
        scaled = stbir_resize_uint8_srgb(image, iw, ih, 0, NULL, dw, dh, 0, STBIR_RGB);
        if (!scaled)
            return 1;
    }
    ox = (w - dw) / 2;
    oy = (h - dh) / 2;

    map = mmap(NULL, s.length, PROT_READ | PROT_WRITE, MAP_SHARED, s.fd, 0);
    if (map == MAP_FAILED)
        return 1;
    if (s.real)
        quiet_console();
    for (y = 0; y < h; ++y) {
        for (x = 0; x < w; ++x) {
            /* les bandes éventuelles prolongent le bord de l'image, sans raccord visible */
            const int ix = x < ox ? 0 : x >= ox + dw ? dw - 1 : x - ox;
            const int iy = y < oy ? 0 : y >= oy + dh ? dh - 1 : y - oy;
            const uint8_t *rgb = scaled + ((size_t)iy * dw + ix) * 3;
            put(&s, map, rotation, w, h, x, y, rgb);
        }
    }
    if (s.real)
        ioctl(s.fd, FBIOBLANK, FB_BLANK_UNBLANK);
    if (verbose)
        fprintf(stderr, "cdplat-splash : %s sur %dx%d (rotation %d) [%s]\n", path, w, h, rotation, s.id);

    munmap(map, s.length);
    close(s.fd);
    return 0;
}
