// 431-display/api-parser/api-parser.c
#include "api-parser/api-parser.h"

#include <string.h>

static bool point(const char *text, int32_t *value)
{
    if (*text == '\0')
        return false;

    int32_t result = 0;
    for (const char *p = text; *p != '\0'; ++p)
    {
        if (*p < '0' || *p > '9')
            return false;

        result = result * 10 + (*p - '0');
        if (result > 65535)
            return false;
    }

    *value = result;
    return true;
}

static bool color(const char *text, display_mif_color_t *value)
{
    while (*text == ' ')
        ++text;
    size_t length = strlen(text);
    while (length > 0 && text[length - 1] == ' ')
        --length;
    if (length != 8 || text[0] != '0' || text[1] != 'x')
        return false;

    uint32_t rgb = 0;
    for (size_t i = 2; i < 8; ++i)
    {
        unsigned char c = (unsigned char)text[i];
        if (c >= '0' && c <= '9')
            c -= '0';
        else if (c >= 'A' && c <= 'F')
            c = (unsigned char)(10 + c - 'A');
        else if (c >= 'a' && c <= 'f')
            c = (unsigned char)(10 + c - 'a');
        else
            return false;
        rgb = (rgb << 4) | c;
    }
    *value = rgb;
    return true;
}

bool api_parse_backlight(const command_t *command, bool *enabled)
{
    if (command->argc != 1)
        return false;

    const char *arg = command->argv[0];
    if (strcmp(arg, "0") != 0 && strcmp(arg, "1") != 0)
        return false;

    *enabled = arg[0] == '1';
    return true;
}

bool api_parse_screen(const command_t *command, display_mif_color_t *rgb)
{
    return command->argc == 1 && color(command->argv[0], rgb);
}

bool api_parse_pixel(const command_t *command, uint16_t *x, uint16_t *y,
                     display_mif_color_t *rgb)
{
    if (command->argc != 3)
        return false;

    int32_t xi, yi;
    if (!point(command->argv[0], &xi) || !point(command->argv[1], &yi))
        return false;

    *x = (uint16_t)xi;
    *y = (uint16_t)yi;
    return color(command->argv[2], rgb);
}

bool api_parse_shape(const command_t *command, uint16_t *x, uint16_t *y,
                     uint16_t *w, uint16_t *h, display_mif_color_t *rgb)
{
    if (command->argc != 4 || command->tail == NULL)
        return false;

    int32_t values[4];
    for (size_t i = 0; i < 4; ++i)
    {
        if (!point(command->argv[i], &values[i]))
            return false;
    }

    *x = (uint16_t)values[0];
    *y = (uint16_t)values[1];
    *w = (uint16_t)values[2];
    *h = (uint16_t)values[3];
    return color(command->tail, rgb);
}
