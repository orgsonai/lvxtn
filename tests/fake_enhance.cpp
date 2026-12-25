// lvxtn-enhance の代わり。GPU も AI も使わず、点をそのまま並べて大きくする。
// モデルの置き場の名前で、GPU が無い時と途中で落ちる時をまねる
#include "Wire.h"

#include <cstdio>
#include <cstring>
#include <vector>

int main(int, char *argv[])
{
    if (std::strstr(argv[1], "no-gpu"))
        return Wire::noGpu;
    Wire::Ask ask;
    while (std::fread(&ask, sizeof ask, 1, stdin) == 1) {
        std::vector<unsigned char> image(size_t(ask.width) * size_t(ask.height) * 3);
        if (std::fread(image.data(), 1, image.size(), stdin) != image.size() || std::strstr(argv[1], "crash"))
            return 1;
        const int scale = ask.drawing ? Wire::drawingScale : Wire::photoScale;
        Wire::Answer answer;
        answer.ok = 1;
        answer.width = ask.width * scale;
        answer.height = ask.height * scale;
        std::fwrite(&answer, sizeof answer, 1, stdout);
        for (int y = 0; y < answer.height; ++y) {
            for (int x = 0; x < answer.width; ++x)
                std::fwrite(&image[(size_t(y / scale) * size_t(ask.width) + size_t(x / scale)) * 3], 1, 3, stdout);
        }
        std::fflush(stdout);
    }
    return 0;
}
