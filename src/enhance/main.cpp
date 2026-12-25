// lvxtn-enhance: 画像を AI で大きく描き直す。GPU の側で落ちても本体が止まらないように、別のプロセスにしてある。
// 頼まれるまで待ち、標準入力が閉じたら終わる。やり取りの形は Wire.h

#include "Wire.h"

#include <gpu.h>
#include <net.h>

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include <unistd.h>

namespace {

struct Model {
    int drawing = -1;
    int clean = -1;
    std::vector<float> weights; // net が中を指したまま使うので、一緒に持つ
    std::unique_ptr<ncnn::Net> net;
};

bool readAll(void *to, size_t size)
{
    return std::fread(to, 1, size, stdin) == size;
}

bool writeAll(int out, const void *from, size_t size)
{
    const char *at = static_cast<const char *>(from);
    while (size > 0) {
        const ssize_t done = ::write(out, at, size);
        if (done <= 0)
            return false;
        at += done;
        size -= size_t(done);
    }
    return true;
}

std::vector<float> readWeights(const std::string &path)
{
    std::vector<float> values;
    FILE *file = std::fopen(path.c_str(), "rb");
    if (!file)
        return values;
    std::fseek(file, 0, SEEK_END);
    const long size = std::ftell(file);
    std::rewind(file);
    if (size > 0) {
        values.resize(size_t(size) / sizeof(float));
        if (std::fread(values.data(), sizeof(float), values.size(), file) != values.size())
            values.clear();
    }
    std::fclose(file);
    return values;
}

bool prepare(Model &model, const std::string &folder, int device, int drawing, int clean)
{
    if (model.net && model.drawing == drawing && model.clean == clean)
        return true;
    model.net.reset(); // weights より先に手放す
    std::string param;
    if (drawing) {
        static const char *const names[] = {"conservative", "denoise1x", "denoise3x"};
        param = folder + "/cugan-up2x.param";
        model.weights = readWeights(folder + "/cugan-up2x-" + names[clean] + ".bin");
    } else {
        // ざらつきを残すモデルと取るモデルは、同じ形をしている。重みを混ぜると、間の強さになる
        param = folder + "/general.param";
        model.weights = readWeights(folder + "/general.bin");
        const std::vector<float> keeps = readWeights(folder + "/general-wdn.bin");
        if (keeps.size() != model.weights.size())
            return false;
        const float part = float(clean) / 2;
        for (size_t i = 0; i < keeps.size(); ++i)
            model.weights[i] = model.weights[i] * part + keeps[i] * (1 - part);
    }
    if (model.weights.empty())
        return false;
    auto net = std::make_unique<ncnn::Net>();
    net->opt.use_vulkan_compute = true;
    net->opt.use_fp16_packed = true;
    net->opt.use_fp16_storage = true;
    net->opt.use_fp16_arithmetic = false; // 入れると、値があふれて絵が壊れることがある
    net->set_vulkan_device(device);
    if (net->load_param(param.c_str()) != 0
        || net->load_model(reinterpret_cast<const unsigned char *>(model.weights.data())) == 0)
        return false;
    model.net = std::move(net);
    model.drawing = drawing;
    model.clean = clean;
    return true;
}

struct Tile {
    int x, y, width, height;
};

// 端の外は、折り返した絵で埋める
int mirrored(int at, int size)
{
    if (size == 1)
        return 0;
    const int period = 2 * (size - 1);
    at = ((at % period) + period) % period;
    return at < size ? at : period - at;
}

ncnn::Mat cut(const std::vector<unsigned char> &image, int width, int height, const Tile &tile, int margin)
{
    // イラストのモデルは、偶数の大きさしか受け取れない
    const int w = tile.width + tile.width % 2 + 2 * margin;
    const int h = tile.height + tile.height % 2 + 2 * margin;
    ncnn::Mat piece(w, h, 3);
    if (piece.empty())
        return piece;
    std::vector<int> columns(static_cast<size_t>(w));
    for (int x = 0; x < w; ++x)
        columns[size_t(x)] = mirrored(tile.x - margin + x, width);
    for (int c = 0; c < 3; ++c) {
        ncnn::Mat channel = piece.channel(c);
        for (int y = 0; y < h; ++y) {
            const unsigned char *from = image.data() + size_t(mirrored(tile.y - margin + y, height)) * size_t(width) * 3;
            float *to = channel.row(y);
            for (int x = 0; x < w; ++x)
                to[x] = float(from[columns[size_t(x)] * 3 + c]) / 255.f;
        }
    }
    return piece;
}

bool enlarge(const Model &model, const std::vector<unsigned char> &image, int width, int height, int side,
             std::vector<unsigned char> &result)
{
    const bool drawing = model.drawing != 0;
    const int scale = drawing ? Wire::drawingScale : Wire::photoScale;
    // 写真のモデルは周り 32 点までしか見ないので、これだけ重ねると継ぎ目が出ない。
    // イラストのモデルは、18 点ずつ外側を削った絵を返す
    const int margin = drawing ? 18 : 32;
    const char *const in = drawing ? "in0" : "data";
    const char *const out = drawing ? "out0" : "output";

    std::vector<Tile> tiles;
    for (int y = 0; y < height; y += side) {
        for (int x = 0; x < width; x += side)
            tiles.push_back({x, y, std::min(side, width - x), std::min(side, height - y)});
    }

    // イラストのモデルは、絵全体の平均を見て強さを決める。分けたままだと 1 枚ごとに変わって継ぎ目が出るので、
    // 先に全部の平均を出し、同じ値を使わせる
    static const char *const gaps[] = {"gap0", "gap1", "gap2", "gap3"};
    std::vector<ncnn::Mat> shared;
    if (drawing && tiles.size() > 1) {
        for (const Tile &tile : tiles) {
            const ncnn::Mat piece = cut(image, width, height, tile, margin);
            if (piece.empty())
                return false;
            ncnn::Extractor run = model.net->create_extractor();
            run.set_light_mode(false); // 途中の結果を残し、4 つ続けて取り出す
            if (run.input(in, piece) != 0)
                return false;
            const float weight = float(double(tile.width) * tile.height / (double(width) * height));
            for (size_t i = 0; i < std::size(gaps); ++i) {
                ncnn::Mat value;
                if (run.extract(gaps[i], value) != 0 || value.empty())
                    return false;
                if (shared.size() <= i) {
                    shared.emplace_back(value.w);
                    shared.back().fill(0.f);
                }
                float *sum = shared[i];
                const float *part = value;
                for (int k = 0; k < value.w; ++k)
                    sum[k] += part[k] * weight;
            }
        }
    }

    result.resize(size_t(width) * size_t(height) * 3 * size_t(scale * scale));
    for (const Tile &tile : tiles) {
        const ncnn::Mat piece = cut(image, width, height, tile, margin);
        if (piece.empty())
            return false;
        ncnn::Extractor run = model.net->create_extractor();
        if (run.input(in, piece) != 0)
            return false;
        for (size_t i = 0; i < shared.size(); ++i) {
            if (run.input(gaps[i], shared[i]) != 0)
                return false;
        }
        ncnn::Mat made;
        const int skip = drawing ? 0 : margin * scale;
        if (run.extract(out, made) != 0 || made.c != 3 || made.w < skip + tile.width * scale
            || made.h < skip + tile.height * scale)
            return false;
        for (int c = 0; c < 3; ++c) {
            const ncnn::Mat channel = made.channel(c);
            for (int y = 0; y < tile.height * scale; ++y) {
                const float *from = channel.row(skip + y) + skip;
                unsigned char *to = result.data()
                    + (size_t(tile.y * scale + y) * size_t(width * scale) + size_t(tile.x * scale)) * 3 + c;
                for (int x = 0; x < tile.width * scale; ++x)
                    to[x * 3] = static_cast<unsigned char>(std::clamp(from[x] * 255.f + 0.5f, 0.f, 255.f));
            }
        }
    }
    return true;
}

// 絵を描くための GPU。CPU で真似をするもの（llvmpipe）は、遅すぎるので使わない
int findDevice()
{
    const int count = ncnn::get_gpu_count();
    const int first = ncnn::get_default_gpu_index();
    if (first >= 0 && first < count && ncnn::get_gpu_info(first).type() != 3)
        return first;
    for (int i = 0; i < count; ++i) {
        if (ncnn::get_gpu_info(i).type() != 3)
            return i;
    }
    return -1;
}

// 一度に描く大きさ。GPU のメモリは、絵の大きさではなくこれで決まる（RTX 5060 Ti で測った値、MB）。
// ほかのアプリと分け合えるよう、今使ってよい量の半分までに収める
int sideFor(int device, bool drawing)
{
    const uint32_t most = ncnn::get_gpu_device(device)->get_heap_budget() / 2;
    if (most >= (drawing ? 1100u : 300u))
        return 384;
    return most >= (drawing ? 260u : 120u) ? 192 : 96;
}

int serve(const std::string &folder, int device, int out)
{
    Model model;
    int limit = 384; // メモリが足りなかった時に下げる
    for (;;) {
        Wire::Ask ask;
        if (!readAll(&ask, sizeof ask))
            return 0; // 本体が終わった
        if (ask.mark != Wire::magic || ask.width < 1 || ask.height < 1 || ask.width > 16384 || ask.height > 16384
            || ask.drawing < 0 || ask.drawing > 1 || ask.clean < 0 || ask.clean > 2)
            return 1;
        std::vector<unsigned char> image(size_t(ask.width) * size_t(ask.height) * 3);
        if (!readAll(image.data(), image.size()))
            return 1;
        std::vector<unsigned char> result;
        bool ok = prepare(model, folder, device, ask.drawing, ask.clean);
        if (ok) {
            int side = std::min(limit, sideFor(device, ask.drawing != 0));
            ok = enlarge(model, image, ask.width, ask.height, side, result);
            // GPU のメモリが足りないのかもしれない。細かく分けてやり直し、次からもその大きさを使う
            while (!ok && side > 96) {
                side /= 2;
                limit = side;
                ok = enlarge(model, image, ask.width, ask.height, side, result);
            }
        }
        Wire::Answer answer;
        const int scale = ask.drawing ? Wire::drawingScale : Wire::photoScale;
        answer.ok = ok ? 1 : 0;
        answer.width = ask.width * scale;
        answer.height = ask.height * scale;
        if (!writeAll(out, &answer, sizeof answer) || (ok && !writeAll(out, result.data(), result.size())))
            return 1;
    }
}

} // namespace

int main(int argc, char *argv[])
{
    if (argc != 2) {
        std::fputs("lvxtn が中で使う道具です。そのままでは使えません。\n", stderr);
        return 2;
    }
    // GPU の部品が標準出力に何か書いても、絵に混ざらないようにする
    const int out = ::dup(STDOUT_FILENO);
    ::dup2(STDERR_FILENO, STDOUT_FILENO);
    ncnn::create_gpu_instance();
    const int device = findDevice();
    const int code = device < 0 ? Wire::noGpu : serve(argv[1], device, out);
    ncnn::destroy_gpu_instance();
    return code;
}
