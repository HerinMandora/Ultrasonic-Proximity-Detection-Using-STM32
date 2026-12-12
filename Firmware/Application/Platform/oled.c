
#include "oled.h"
#include "oled_font.h"
#include <string.h>

enum {
    OLED_WIDTH = 128,
    OLED_PAGES = 8,
    GLYPH_WIDTH = 5,
    CHAR_WIDTH = 6,
    DISPLAY_PERIOD_MS = 250,
    RETRY_MS = 1000,
    TRANSFER_TIMEOUT_MS = 30,
    ADDRESS_LOW = 0x3c,
    ADDRESS_HIGH = 0x3d,
    UNIT_GAP = 18
};

typedef enum {
    IDLE,
    INITIALIZE,
    SET_WINDOW,
    SEND_PAGE,
    DISPLAY_ON
} DisplayStage;

typedef enum {
    TRANSFER_PENDING,
    TRANSFER_OK,
    TRANSFER_ERROR
} TransferEvent;

static I2C_HandleTypeDef *bus;

static uint8_t pixels[OLED_PAGES][OLED_WIDTH];
static uint8_t tx[OLED_WIDTH + 1];

static uint8_t address = ADDRESS_LOW;
static uint8_t page;

static bool initialized;
static bool display_on;

static uint32_t ready_after;
static uint32_t transaction_start;

static DisplayStage stage;
static volatile TransferEvent event;

static const uint8_t init_commands[] = {
    0x00, 0xae,
    0xd5, 0x80, 0xa8, 0x3f,
    0xd3, 0x00, 0x40,
    0x8d, 0x14,
    0x20, 0x00,
    0xa1, 0xc8, 0xda, 0x12,
    0x81, 0x7f, 0xd9, 0xf1, 0xdb, 0x40,
    0xa4, 0xa6, 0x2e
};

static const uint8_t window_commands[] = {
    0x00, 0x21, 0, OLED_WIDTH - 1,
    0x22, 0, OLED_PAGES - 1
};

static const uint8_t on_command[] = {
    0x00, 0xaf
};

/* Expand a font column to double height. */
static uint16_t double_column(uint8_t column)
{
    uint16_t expanded = 0U;

    for (unsigned bit = 0; bit < 7U; ++bit) {
        if ((column & (1U << bit)) != 0U) {
            expanded |= (uint16_t)(3U << (2U * bit));
        }
    }

    return expanded;
}

/* Draw normal or double-size text. */
static void draw_text(unsigned row, unsigned x,
                      const char *label, bool large)
{
    const unsigned scale = large ? 2U : 1U;

    if (row >= OLED_PAGES ||
        (large && row + 1U >= OLED_PAGES)) {
        return;
    }

    for (; *label != '\0' &&
           x + CHAR_WIDTH * scale <= OLED_WIDTH;
         ++label, x += CHAR_WIDTH * scale) {

        const unsigned ch = (unsigned char)*label;

        if (ch < ' ' || ch > 'm') {
            continue;
        }

        const uint8_t *glyph = oled_font[ch - ' '];

        for (unsigned i = 0; i < GLYPH_WIDTH; ++i) {

            if (large) {
                const uint16_t column =
                    double_column(glyph[i]);

                const unsigned column_x = x + 2U * i;

                pixels[row][column_x] =
                    pixels[row][column_x + 1U] =
                    (uint8_t)column;

                pixels[row + 1U][column_x] =
                    pixels[row + 1U][column_x + 1U] =
                    (uint8_t)(column >> 8U);

            } else {
                pixels[row][x + i] = glyph[i];
            }
        }
    }
}

static unsigned centered_x(size_t width)
{
    return width < OLED_WIDTH
        ? (unsigned)((OLED_WIDTH - width) / 2U)
        : 0U;
}

/* Draw horizontally centered text. */
static void draw_centered(unsigned row,
                          const char *text,
                          bool large)
{
    const unsigned scale = large ? 2U : 1U;
    const size_t width = strlen(text) * CHAR_WIDTH * scale;

    draw_text(row, centered_x(width), text, large);
}

/* Convert millimeters into centimeters with one decimal. */
static void format_distance(char output[7],
                            uint16_t millimeters)
{
    const unsigned centimeters = millimeters / 10U;
    char *next = output;

    for (unsigned place = 1000U;
         place > 1U;
         place /= 10U) {

        if (centimeters >= place) {
            *next++ = (char)(
                '0' + (centimeters / place) % 10U
            );
        }
    }

    *next++ = (char)('0' + centimeters % 10U);
    *next++ = '.';
    *next++ = (char)('0' + millimeters % 10U);
    *next = '\0';
}

/* Draw the complete OLED screen. */
static void render(bool distance_valid,
                   uint16_t distance_mm,
                   const char *status)
{
    char distance[7] = "--";

    if (distance_valid) {
        format_distance(distance, distance_mm);
    }

    memset(pixels, 0, sizeof pixels);

    /* Top heading */
    draw_centered(0U, "DISTANCE:", false);

    /* Distance and unit */
    const unsigned number_width =
        (unsigned)strlen(distance) * CHAR_WIDTH * 2U;

    const unsigned total_width =
        number_width + UNIT_GAP + 2U * CHAR_WIDTH;

    const unsigned x = centered_x(total_width);

    draw_text(2U, x, distance, true);

    draw_text(
        3U,
        x + number_width + UNIT_GAP,
        "CM",
        false
    );

    /* Horizontal separator */
    for (unsigned i = 8U; i < OLED_WIDTH - 8U; ++i) {
        pixels[5U][i] = 0x01U;
    }

    /* Large status when it fits, normal otherwise */
    const bool large_status =
        strlen(status) * CHAR_WIDTH * 2U <= OLED_WIDTH;

    draw_centered(6U, status, large_status);
}

/* Recover from an unsuccessful display transfer. */
static void failure(uint32_t now, bool reset_peripheral)
{
    if (stage == INITIALIZE) {
        address = address == ADDRESS_LOW
            ? ADDRESS_HIGH
            : ADDRESS_LOW;
    }

    stage = IDLE;
    initialized = false;
    display_on = false;
    ready_after = now + RETRY_MS;

    if (reset_peripheral) {
        (void)HAL_I2C_DeInit(bus);

        __HAL_RCC_I2C1_FORCE_RESET();
        __HAL_RCC_I2C1_RELEASE_RESET();

        (void)HAL_I2C_Init(bus);
    }
}

static bool start(DisplayStage next,
                  const uint8_t *data,
                  uint16_t length,
                  uint32_t now)
{
    stage = next;

    if (__HAL_I2C_GET_FLAG(bus, I2C_FLAG_BUSY) != RESET) {
        failure(now, false);
        return false;
    }

    memcpy(tx, data, length);

    event = TRANSFER_PENDING;
    transaction_start = now;

    if (HAL_I2C_Master_Transmit_IT(
            bus,
            (uint16_t)(address << 1U),
            tx,
            length
        ) != HAL_OK) {

        failure(now, true);
        return false;
    }

    return true;
}

static void send_page(uint32_t now)
{
    uint8_t data[OLED_WIDTH + 1];

    data[0] = 0x40;

    memcpy(&data[1], pixels[page], OLED_WIDTH);

    (void)start(SEND_PAGE, data, sizeof data, now);
}

void oled_init(I2C_HandleTypeDef *i2c)
{
    bus = i2c;
    ready_after = HAL_GetTick();
}

void oled_done_irq(I2C_HandleTypeDef *i2c, bool success)
{
    if (i2c == bus) {
        event = success ? TRANSFER_OK : TRANSFER_ERROR;
    }
}

void oled_poll(uint32_t now_ms,
               bool distance_valid,
               uint16_t distance_mm,
               const char *status,
               bool motion_enabled)
{
    (void)motion_enabled;

    if (stage == IDLE) {

        if ((int32_t)(now_ms - ready_after) < 0) {
            return;
        }

        if (!initialized) {

            (void)start(
                INITIALIZE,
                init_commands,
                sizeof init_commands,
                now_ms
            );

        } else {

            render(distance_valid, distance_mm, status);

            page = 0;
            ready_after = now_ms + DISPLAY_PERIOD_MS;

            (void)start(
                SET_WINDOW,
                window_commands,
                sizeof window_commands,
                now_ms
            );
        }

        return;
    }

    const TransferEvent transfer = event;

    if (transfer == TRANSFER_PENDING) {

        if (now_ms - transaction_start >= TRANSFER_TIMEOUT_MS) {
            failure(now_ms, true);
        }

        return;
    }

    if (transfer == TRANSFER_ERROR) {
        failure(now_ms, true);
        return;
    }

    if (__HAL_I2C_GET_FLAG(bus, I2C_FLAG_BUSY) != RESET) {

        if (now_ms - transaction_start >= TRANSFER_TIMEOUT_MS) {
            failure(now_ms, true);
        }

        return;
    }

    switch (stage) {

    case INITIALIZE:
        initialized = true;
        break;

    case SET_WINDOW:
        send_page(now_ms);
        return;

    case SEND_PAGE:
        ++page;

        if (page < OLED_PAGES) {
            send_page(now_ms);
            return;
        }

        if (!display_on) {

            (void)start(
                DISPLAY_ON,
                on_command,
                sizeof on_command,
                now_ms
            );

            return;
        }

        break;

    case DISPLAY_ON:
        display_on = true;
        break;

    case IDLE:
    default:
        break;
    }

    stage = IDLE;
}
