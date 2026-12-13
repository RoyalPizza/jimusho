#include "fill.hpp"

#include <algorithm>
#include <cstdlib>
#include <vector>

constexpr int FULL = 255;
constexpr int PERCENT = 100;

// A pixel where a run starts that still has to be filled.
struct Seed
{
    int x;
    int y;
};

static bool matches(uint32_t pixel, uint32_t target, int limit);
static bool fillable(const Image& image, const Mask& out, const Mask* limit, uint32_t target,
                     int threshold, int x, int y);

bool fill_region(const Image& image, int x, int y, int tolerance, const Mask* limit, Mask& out)
{
    mask_create(out, PixelRect{ 0, 0, image.width, image.height });
    if (x < 0 || y < 0 || x >= image.width || y >= image.height)
    {
        return false;
    }
    if (limit != nullptr && mask_at(*limit, x, y) == 0)
    {
        return false;
    }

    uint32_t target = image.pixels[(size_t)y * (size_t)image.width + (size_t)x];
    int threshold = std::clamp(tolerance, 0, PERCENT) * FULL / PERCENT;

    // Scanline fill with an explicit stack: fills whole runs and never recurses, so a huge
    // area can't overflow the call stack.
    std::vector<Seed> stack;
    stack.push_back(Seed{ x, y });
    while (!stack.empty())
    {
        Seed seed = stack.back();
        stack.pop_back();

        int row = seed.y;
        int left = seed.x;
        if (!fillable(image, out, limit, target, threshold, left, row))
        {
            continue;
        }

        // Grow the run to the left and right as far as it goes.
        while (left > 0 && fillable(image, out, limit, target, threshold, left - 1, row))
        {
            left--;
        }
        int right = seed.x;
        while (right + 1 < image.width &&
               fillable(image, out, limit, target, threshold, right + 1, row))
        {
            right++;
        }

        uint8_t* cells = &out.coverage[(size_t)row * (size_t)out.width];
        for (int i = left; i <= right; i++)
        {
            cells[i] = FULL;
        }

        // Seed the rows above and below at every start of a fillable run.
        for (int next_row = row - 1; next_row <= row + 1; next_row += 2)
        {
            if (next_row < 0 || next_row >= image.height)
            {
                continue;
            }
            bool in_run = false;
            for (int i = left; i <= right; i++)
            {
                bool ok = fillable(image, out, limit, target, threshold, i, next_row);
                if (ok && !in_run)
                {
                    stack.push_back(Seed{ i, next_row });
                }
                in_run = ok;
            }
        }
    }
    return true;
}

static bool matches(uint32_t pixel, uint32_t target, int limit)
{
    // All fully transparent pixels look the same, whatever colour they hold.
    if (pixel_a(pixel) == 0 && pixel_a(target) == 0)
    {
        return true;
    }

    int difference = std::abs((int)pixel_a(pixel) - (int)pixel_a(target));
    difference = std::max(difference, std::abs((int)pixel_r(pixel) - (int)pixel_r(target)));
    difference = std::max(difference, std::abs((int)pixel_g(pixel) - (int)pixel_g(target)));
    difference = std::max(difference, std::abs((int)pixel_b(pixel) - (int)pixel_b(target)));
    return difference <= limit;
}

static bool fillable(const Image& image, const Mask& out, const Mask* limit, uint32_t target,
                     int threshold, int x, int y)
{
    size_t index = (size_t)y * (size_t)image.width + (size_t)x;
    if (out.coverage[index] != 0)
    {
        return false;
    }
    if (limit != nullptr && mask_at(*limit, x, y) == 0)
    {
        return false;
    }
    return matches(image.pixels[index], target, threshold);
}
