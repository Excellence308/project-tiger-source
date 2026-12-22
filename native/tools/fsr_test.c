// SPDX-License-Identifier: GPL-2.0-or-later
// fsr_test: runs the FSR 1 compute shaders (src/fsr.c) on a Vulkan device (lavapipe works) and
// compares them with a C reference. Pass --dump to save the shaders and test images.
// Run with make check-display from native/.
#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>

#include "../src/fsr.h"

#define CK(x) do { VkResult r_ = (x); if (r_) { fprintf(stderr, "%s failed: %d (line %d)\n", #x, r_, __LINE__); exit(1); } } while (0)

// ---- C reference ----
typedef struct { float r, g, b; } V3;
static int IW, IH;
static float* SRC;  // rgba
static V3 px(const float* img, int w, int h, int x, int y) {
    x = x < 0 ? 0 : x >= w ? w - 1 : x;
    y = y < 0 ? 0 : y >= h ? h - 1 : y;
    const float* p = img + ((size_t)y * w + x) * 4;
    return (V3){p[0], p[1], p[2]};
}
static float L(V3 c) { return 0.5f * c.r + 0.5f * c.b + c.g; }
static float satf(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static void set(float* dx, float* dy, float* len, float w, float A, float Bv, float Cv, float Dv, float E) {
    float dc = Dv - Cv, cb = Cv - Bv, lx = 1.0f / fmaxf(fmaxf(fabsf(dc), fabsf(cb)), 1e-8f), dX = Dv - Bv;
    lx = satf(fabsf(dX) * lx); lx *= lx;
    *dx += dX * w; *len += lx * w;
    float ec = E - Cv, ca = Cv - A, ly = 1.0f / fmaxf(fmaxf(fabsf(ec), fabsf(ca)), 1e-8f), dY = E - A;
    ly = satf(fabsf(dY) * ly); ly *= ly;
    *dy += dY * w; *len += ly * w;
}
static V3 easu_ref(int ox, int oy, const float c[12]) {
    float ppx = ox * c[0] + c[2], ppy = oy * c[1] + c[3];
    float fpx = floorf(ppx), fpy = floorf(ppy);
    ppx -= fpx; ppy -= fpy;
    int ix = (int)fpx, iy = (int)fpy;
#define T(dx, dy) px(SRC, IW, IH, ix + (dx), iy + (dy))
    V3 cb = T(0, -1), cc = T(1, -1), ce = T(-1, 0), cf = T(0, 0), cg = T(1, 0), ch = T(2, 0), ci = T(-1, 1), cj = T(0, 1), ck = T(1, 1),
       cl = T(2, 1), cn = T(0, 2), co = T(1, 2);
    float dx = 0, dy = 0, len = 0;
    set(&dx, &dy, &len, (1 - ppx) * (1 - ppy), L(cb), L(ce), L(cf), L(cg), L(cj));
    set(&dx, &dy, &len, ppx * (1 - ppy), L(cc), L(cf), L(cg), L(ch), L(ck));
    set(&dx, &dy, &len, (1 - ppx) * ppy, L(cf), L(ci), L(cj), L(ck), L(cn));
    set(&dx, &dy, &len, ppx * ppy, L(cg), L(cj), L(ck), L(cl), L(co));
    float dirR = dx * dx + dy * dy;
    int zro = dirR < 1.0f / 32768.0f;
    dirR = 1.0f / sqrtf(fmaxf(dirR, 1.0f / 32768.0f));
    if (zro) { dirR = 1; dx = 1; }
    dx *= dirR; dy *= dirR;
    len *= 0.5f; len *= len;
    float st = (dx * dx + dy * dy) / fmaxf(fabsf(dx), fabsf(dy));
    float l2x = 1 + (st - 1) * len, l2y = 1 - 0.5f * len, lob = 0.5f + ((0.25f - 0.04f) - 0.5f) * len, clp = 1.0f / lob;
    V3 tc[12] = {cb, cc, ci, cj, cf, ce, ck, cl, ch, cg, co, cn};
    int to[12][2] = {{0, -1}, {1, -1}, {-1, 1}, {0, 1}, {0, 0}, {-1, 0}, {1, 1}, {2, 1}, {2, 0}, {1, 0}, {1, 2}, {0, 2}};
    V3 a = {0, 0, 0};
    float aw = 0;
    for (int t = 0; t < 12; t++) {
        float ofx = to[t][0] - ppx, ofy = to[t][1] - ppy;
        float vx = (ofx * dx + ofy * dy) * l2x, vy = (ofy * dx - ofx * dy) * l2y;
        float d2 = fminf(vx * vx + vy * vy, clp);
        float wB = 0.4f * d2 - 1, wA = lob * d2 - 1;
        wB *= wB; wA *= wA;
        wB = 25.0f / 16.0f * wB - (25.0f / 16.0f - 1);
        float w = wB * wA;
        a.r += tc[t].r * w; a.g += tc[t].g * w; a.b += tc[t].b * w; aw += w;
    }
    V3 r = {a.r / aw, a.g / aw, a.b / aw};
    V3 mn = {fminf(fminf(cf.r, cg.r), fminf(cj.r, ck.r)), fminf(fminf(cf.g, cg.g), fminf(cj.g, ck.g)), fminf(fminf(cf.b, cg.b), fminf(cj.b, ck.b))};
    V3 mx = {fmaxf(fmaxf(cf.r, cg.r), fmaxf(cj.r, ck.r)), fmaxf(fmaxf(cf.g, cg.g), fmaxf(cj.g, ck.g)), fmaxf(fmaxf(cf.b, cg.b), fmaxf(cj.b, ck.b))};
    r.r = fminf(mx.r, fmaxf(mn.r, r.r)); r.g = fminf(mx.g, fmaxf(mn.g, r.g)); r.b = fminf(mx.b, fmaxf(mn.b, r.b));
    return r;
#undef T
}

// ---- Vulkan ----
static VkDevice dev;
static VkPhysicalDevice pd;
static uint32_t find_mem(uint32_t bits, VkMemoryPropertyFlags want) {
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(pd, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
        if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & want) == want) return i;
    if (want == VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) return find_mem(bits, 0);
    fprintf(stderr, "no compatible memory type for flags %x\n", want);
    exit(1);
}
typedef struct { VkImage img; VkDeviceMemory mem; VkImageView view; } Img;
static Img mkimg(uint32_t w, uint32_t h, VkFormat f, VkImageUsageFlags u) {
    Img r;
    VkImageCreateInfo ii = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, 0, 0, VK_IMAGE_TYPE_2D, f, {w, h, 1}, 1, 1, VK_SAMPLE_COUNT_1_BIT,
                            VK_IMAGE_TILING_OPTIMAL, u, VK_SHARING_MODE_EXCLUSIVE, 0, 0, VK_IMAGE_LAYOUT_UNDEFINED};
    CK(vkCreateImage(dev, &ii, 0, &r.img));
    VkMemoryRequirements mr;
    vkGetImageMemoryRequirements(dev, r.img, &mr);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, 0, mr.size, find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
    CK(vkAllocateMemory(dev, &ai, 0, &r.mem));
    CK(vkBindImageMemory(dev, r.img, r.mem, 0));
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, 0, 0, r.img, VK_IMAGE_VIEW_TYPE_2D, f, {0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    CK(vkCreateImageView(dev, &vi, 0, &r.view));
    return r;
}
static void barrier(VkCommandBuffer cb, VkImage img, VkImageLayout from, VkImageLayout to) {
    VkImageMemoryBarrier b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, 0, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT,
                              from, to, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, img, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, 0, 0, 0, 1, &b);
}
static void ppm(const char* path, const float* p, int w, int h) {
    FILE* f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++)
        for (int c = 0; c < 3; c++) fputc((int)(satf(p[i * 4 + c]) * 255 + 0.5f), f);
    fclose(f);
}

static double srgb_light(double x) {
    return x <= 0.04045 ? x / 12.92 : pow((x + 0.055) / 1.055, 2.4);
}

static double sdr_ref(double x, double gamma) {
    double linear = srgb_light(x);
    double adjusted = pow(linear, 2.4 / (3.4 - gamma));
    return adjusted < 0.0031308 ? adjusted * 12.92 : 1.055 * pow(adjusted, 1.0 / 2.4) - 0.055;
}

// Evaluate the Hermite basis directly, taking the endpoint slope from
// the reference transfer function independently of the GPU coefficients.
static float gamma_ref(float x, float gamma) {
    const double mid = 0.5, dx = 1e-5;
    if (gamma <= 1 || x >= mid) return 255 * sdr_ref(x, gamma);
    const double knee = 0.04045, span = mid - knee;
    if (x <= knee) return 255 * x;
    double t = (x - knee) / span, u = 1 - t;
    double slope = (sdr_ref(mid + dx, gamma) - sdr_ref(mid - dx, gamma)) / (2 * dx);
    return 255 * (u * u * ((1 + 2 * t) * knee + t * span) +
                  t * t * ((1 + 2 * u) * sdr_ref(mid, gamma) - u * span * slope));
}

static int ten_bit, max_code = 255;
static int channel(const uint8_t* data, size_t i) {
    if (!ten_bit) return data[i];
    uint32_t word;
    memcpy(&word, data + (i & ~(size_t)3), sizeof word);
    return (i & 3) == 3 ? (int)(word >> 30) * 341 : (int)(word >> (10 * (i & 3))) & 1023;
}

// Each column has a single input code. A linear ramp is also invariant
// under RCAS. Check the spatial mean so plain nearest rounding fails even
// when individual samples are within one code of the reference.
static int check_ramp(const uint8_t* pixels, int w, int h, float gamma) {
    int errors = 0, reversals = 0;
    float prev = 0, worst = 0;
    for (int x = 0; x <= max_code; x++) {
        float ref = gamma_ref((float)x / max_code, gamma) * (max_code / 255.f);
        int sum = 0;
        for (int y = 0; y < h; y++) {
            const uint8_t* p = pixels + (y * w + x) * 4;
            int value = channel(p, 0);
            errors += value != channel(p, 1) || value != channel(p, 2) || channel(p, 3) != max_code;
            errors += fabsf(value - ref) > 1;
            if (!x || x == max_code || gamma == 1 || (gamma > 1 && x <= 0.04045 * max_code))
                errors += value != x;
            sum += value;
        }
        float mean = (float)sum / h;
        worst = fmaxf(worst, fabsf(mean - ref));
        // Every input step must remain distinguishable in the spatial mean.
        reversals += x && mean <= prev;
        prev = mean;
    }
    printf("ramp gamma %.4f: %d reversals, worst mean error %.4f codes, %d pixel errors\n",
           gamma, reversals, worst, errors);
    return errors || reversals || worst > 0.05f;
}

// Average light over one complete threshold tile, including the actual
// RGBA8 source -> RGB10A2 output case. Normalize the error by the light
// difference between adjacent codes at the target, not by peak white.
static int check_light(const uint8_t* pixels, int w, float gamma, const uint8_t patch[4]) {
    int errors = 0;
    double worst = 0;
    for (int c = 0; c < 3; c++) {
        double target = gamma_ref(patch[c] / 255.f, gamma) / 255.;
        int lo = (int)floor(target * max_code);
        double lower = srgb_light((double)lo / max_code);
        double upper = srgb_light((double)(lo + 1) / max_code);
        int high_count = 0;
        int first = channel(pixels, c);
        for (int y = 0; y < 256; y++)
            for (int x = 0; x < 256; x++) {
                int code = channel(pixels, (y * w + x) * 4 + c);
                errors += code < lo || code > lo + 1;
                if (gamma >= 1 && patch[c] <= 0.04045 * 255)
                    errors += (code >> (ten_bit ? 2 : 0)) != patch[c];
                if (gamma == 1) errors += code != first;
                high_count += code == lo + 1;
            }
        // At neutral the shader passes values through. An 8 -> 10 bit
        // UNORM store rounds once, with no spatial mixing.
        if (gamma == 1) {
            errors += fabs(first - target * max_code) > 0.5 + max_code / 4096.;
            continue;
        }
        double mean = lower + (upper - lower) * high_count / (256 * 256);
        double error = fabs(mean - srgb_light(target)) / (upper - lower);
        worst = fmax(worst, error);
        // The interval that straddles the sRGB knee is only partly nonlinear.
        errors += error > (lo == (int)(0.04045 * max_code) ? 0.004 : 0.0005);
    }
    if (gamma == 1) printf("RGB neutral pass-through: %d errors\n", errors);
    else printf("RGB light gamma %.4f: worst error %.6f steps, %d errors\n", gamma, worst, errors);
    return errors != 0;
}

int main(int argc, char** argv) {
    int dump = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--dump")) dump = 1;
        if (!strcmp(argv[i], "--10bit")) ten_bit = 1;
    }
    max_code = ten_bit ? 1023 : 255;
    IW = 96; IH = 96;
    int OW = max_code + 2, OH = 257;  // full ramp with a clamped right edge, partial workgroups
    SRC = malloc((size_t)IW * IH * 16);
    for (int y = 0; y < IH; y++)  // a test card: diagonal edge, thin lines, a gradient, a disc
        for (int x = 0; x < IW; x++) {
            float* p = SRC + ((size_t)y * IW + x) * 4;
            float v = (x + y * 0.6f) > 50 ? 0.85f : 0.1f;
            if (x % 13 == 0 && y < 30) v = 1;
            if (y > 40) v = x / (float)IW;
            float dx = x - 70, dy = y - 18;
            int disc = dx * dx + dy * dy < 100;
            p[0] = disc ? 0.9f : v; p[1] = disc ? 0.2f : v * 0.8f; p[2] = disc ? 0.1f : v * 0.6f; p[3] = 1;
        }
    VkInstance inst;
    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO, 0, "fsr_test", 1, 0, 0, VK_API_VERSION_1_2};
    VkInstanceCreateInfo ici = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, 0, 0, &app};
    CK(vkCreateInstance(&ici, 0, &inst));
    uint32_t n = 1;
    VkResult result = vkEnumeratePhysicalDevices(inst, &n, &pd);
    if (result < 0 || !n) { fprintf(stderr, "No Vulkan device available\n"); return 1; }
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(pd, &props);
    printf("Device: %s\n", props.deviceName);
    float prio = 1;
    VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, 0, 0, 0, 1, &prio};
    VkDeviceCreateInfo dci = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, 0, 0, 1, &qi};
    VkPhysicalDeviceFeatures features = {0};
    VkFormat format = ten_bit ? VK_FORMAT_A2B10G10R10_UNORM_PACK32 : VK_FORMAT_R8G8B8A8_UNORM;
    if (ten_bit) {
        VkPhysicalDeviceFeatures have;
        VkFormatProperties props;
        vkGetPhysicalDeviceFeatures(pd, &have);
        vkGetPhysicalDeviceFormatProperties(pd, format, &props);
        if (!have.shaderStorageImageExtendedFormats || !(props.optimalTilingFeatures & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT)) {
            puts("SKIP: device lacks RGB10A2 storage images");
            return 0;
        }
        features.shaderStorageImageExtendedFormats = VK_TRUE;
        dci.pEnabledFeatures = &features;
    }
    CK(vkCreateDevice(pd, &dci, 0, &dev));
    VkQueue q;
    vkGetDeviceQueue(dev, 0, 0, &q);

    Img in = mkimg(IW, IH, VK_FORMAT_R32G32B32A32_SFLOAT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    Img mid = mkimg(OW, OH, format, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                    VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
    Img out = mkimg(OW, OH, format, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    size_t bsz = (size_t)OW * OH * 4 * 2 + (size_t)IW * IH * 16;
    VkBuffer buf;
    VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, 0, 0, bsz, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT};
    CK(vkCreateBuffer(dev, &bi, 0, &buf));
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(dev, buf, &mr);
    VkDeviceMemory bm;
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, 0, mr.size,
                               find_mem(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
    CK(vkAllocateMemory(dev, &ai, 0, &bm));
    vkBindBufferMemory(dev, buf, bm, 0);
    char* map;
    vkMapMemory(dev, bm, 0, bsz, 0, (void**)&map);
    memcpy(map, SRC, (size_t)IW * IH * 16);

    VkSamplerCreateInfo sci = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, NULL, 0, VK_FILTER_NEAREST, VK_FILTER_NEAREST,
                               VK_SAMPLER_MIPMAP_MODE_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                               VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE};
    VkSampler sampler;
    CK(vkCreateSampler(dev, &sci, NULL, &sampler));
    VkDescriptorSetLayoutBinding lb[3] = {{0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, 0},
                                          {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, 0},
                                          {2, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, &sampler}};
    VkDescriptorSetLayoutCreateInfo dl = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, 0, 0, 3, lb};
    VkDescriptorSetLayout dsl;
    CK(vkCreateDescriptorSetLayout(dev, &dl, 0, &dsl));
    VkPushConstantRange pcr = {VK_SHADER_STAGE_COMPUTE_BIT, 0, 48};
    VkPipelineLayoutCreateInfo pli = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, 0, 0, 1, &dsl, 1, &pcr};
    VkPipelineLayout pl;
    CK(vkCreatePipelineLayout(dev, &pli, 0, &pl));
    VkPipeline pipe[3];
    for (int i = 0; i < 3; i++) {
        size_t nw;
        uint32_t* code = i == 0 ? fsr_easu_spirv(&nw, ten_bit) : i == 1 ? fsr_rcas_spirv(&nw, ten_bit) : display_gamma_spirv(&nw, ten_bit);
        if (dump) {
            const char* paths[] = {"fsr_easu.spv", "fsr_rcas.spv", "display_gamma.spv"};
            FILE* f = fopen(paths[i], "wb");
            if (!f) return 1;
            fwrite(code, 4, nw, f);
            fclose(f);
        }
        VkShaderModuleCreateInfo smi = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, 0, 0, nw * 4, code};
        VkShaderModule sm;
        CK(vkCreateShaderModule(dev, &smi, 0, &sm));
        VkComputePipelineCreateInfo cpi = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, 0, 0,
                                           {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, 0, 0, VK_SHADER_STAGE_COMPUTE_BIT, sm, "main"}, pl};
        CK(vkCreateComputePipelines(dev, 0, 1, &cpi, 0, &pipe[i]));
        free(code);
    }
    VkDescriptorPoolSize ps[3] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 2}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 2}, {VK_DESCRIPTOR_TYPE_SAMPLER, 2}};
    VkDescriptorPoolCreateInfo dpi = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, 0, 0, 2, 3, ps};
    VkDescriptorPool dp;
    CK(vkCreateDescriptorPool(dev, &dpi, 0, &dp));
    VkDescriptorSet ds[2];
    VkDescriptorSetLayout two[2] = {dsl, dsl};
    VkDescriptorSetAllocateInfo dai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, 0, dp, 2, two};
    CK(vkAllocateDescriptorSets(dev, &dai, ds));
    VkDescriptorImageInfo ii[4] = {{0, in.view, VK_IMAGE_LAYOUT_GENERAL}, {0, mid.view, VK_IMAGE_LAYOUT_GENERAL},
                                   {0, mid.view, VK_IMAGE_LAYOUT_GENERAL}, {0, out.view, VK_IMAGE_LAYOUT_GENERAL}};
    VkWriteDescriptorSet wr[4];
    for (int i = 0; i < 4; i++)
        wr[i] = (VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, 0, ds[i / 2], (uint32_t)(i & 1), 0, 1,
                                       (i & 1) ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, &ii[i]};
    vkUpdateDescriptorSets(dev, 4, wr, 0, 0);

    VkCommandPool cp;
    VkCommandPoolCreateInfo cpci = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, 0, 0, 0};
    CK(vkCreateCommandPool(dev, &cpci, 0, &cp));
    VkCommandBuffer cb;
    VkCommandBufferAllocateInfo cbai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, 0, cp, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
    CK(vkAllocateCommandBuffers(dev, &cbai, &cb));
    VkCommandBufferBeginInfo cbbi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    vkBeginCommandBuffer(cb, &cbbi);
    barrier(cb, in.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
    barrier(cb, mid.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
    barrier(cb, out.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
    VkBufferImageCopy c0 = {0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {IW, IH, 1}};
    vkCmdCopyBufferToImage(cb, buf, in.img, VK_IMAGE_LAYOUT_GENERAL, 1, &c0);
    barrier(cb, in.img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL);
    float ce[12], cr[12];
    fsr_easu_consts(ce, IW, IH, OW, OH);
    fsr_rcas_consts(cr, OW, OH, 0.2f, 1.0f);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipe[0]);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pl, 0, 1, &ds[0], 0, 0);
    vkCmdPushConstants(cb, pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 48, ce);
    vkCmdDispatch(cb, (OW + 7) / 8, (OH + 7) / 8, 1);
    barrier(cb, mid.img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipe[1]);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pl, 0, 1, &ds[1], 0, 0);
    vkCmdPushConstants(cb, pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 48, cr);
    vkCmdDispatch(cb, (OW + 7) / 8, (OH + 7) / 8, 1);
    barrier(cb, out.img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL);
    size_t o1 = (size_t)IW * IH * 16, o2 = o1 + (size_t)OW * OH * 4;
    VkBufferImageCopy c1 = {o1, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {OW, OH, 1}};
    VkBufferImageCopy c2 = {o2, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {OW, OH, 1}};
    vkCmdCopyImageToBuffer(cb, mid.img, VK_IMAGE_LAYOUT_GENERAL, buf, 1, &c1);
    vkCmdCopyImageToBuffer(cb, out.img, VK_IMAGE_LAYOUT_GENERAL, buf, 1, &c2);
    vkEndCommandBuffer(cb);
    VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, 0, 0, 0, 0, 1, &cb};
    CK(vkQueueSubmit(q, 1, &si, 0));
    vkQueueWaitIdle(q);

    // compare EASU with the C version; check RCAS keeps flat areas and stays in range
    uint8_t* gm = (uint8_t*)(map + o1);
    uint8_t* go = (uint8_t*)(map + o2);
    float* easu = malloc((size_t)OW * OH * 16), *rc = malloc((size_t)OW * OH * 16), *ref = malloc((size_t)OW * OH * 16);
    double maxd = 0;
    for (int y = 0; y < OH; y++)
        for (int x = 0; x < OW; x++) {
            V3 r = easu_ref(x, y, ce);
            float* e = easu + ((size_t)y * OW + x) * 4, *rr = ref + ((size_t)y * OW + x) * 4, *o = rc + ((size_t)y * OW + x) * 4;
            rr[0] = r.r; rr[1] = r.g; rr[2] = r.b; rr[3] = 1;
            for (int c = 0; c < 4; c++) {
                size_t i = ((size_t)y * OW + x) * 4 + c;
                e[c] = (float)channel(gm, i) / max_code;
                o[c] = (float)channel(go, i) / max_code;
            }
            for (int c = 0; c < 3; c++) { double d = fabs(e[c] - rr[c]); if (d > maxd) maxd = d; }
        }
    if (dump) {
        ppm("fsr_in.ppm", SRC, IW, IH);
        ppm("fsr_easu.ppm", easu, OW, OH);
        ppm("fsr_ref.ppm", ref, OW, OH);
        ppm("fsr_rcas.ppm", rc, OW, OH);
    }
    // flat region check (top-left corner of the input is flat 0.1 except the lines at x%13==0)
    printf("EASU vs C reference: max difference %.5f\n", maxd);
    size_t flat = (size_t)(9 * OW + 9 * OW / 257) * 4;
    printf("flat pixel: in %.3f  easu %.3f  rcas %.3f\n", SRC[(5 * IW + 5) * 4], easu[flat], rc[flat]);
    // Repeat with the same descriptors and different push constants. Compare
    // gamma-only against EASU pixels and fused RCAS against its neutral output.
    int bad = fabsf(rc[flat] - 0.1f) > 0.01f;
    const float levels[] = {0.1f, 0.625f, 0.75f, 0.99f, 1.0f, 1.01f, 1.25f, 1.5f, 1.0f / 0.6f, 2.0f};
    enum { CARD, RAMP, PATCH, SHADOW };
    const uint8_t patches[][4] = {{16, 48, 128, 255}, {1, 2, 10, 255}};
    Img source = mid;
    for (int pattern = CARD; pattern <= SHADOW; pattern++) {
        const uint8_t* patch = patches[pattern == SHADOW];
        if (pattern == PATCH && ten_bit) {
            // VideoOut normally samples an 8-bit game image even on a 10-bit display.
            source = mkimg(OW, OH, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT);
            ii[2].imageView = source.view;
            vkUpdateDescriptorSets(dev, 1, &wr[2], 0, NULL);
        }
        if (pattern != CARD) {
            // Upload the synthetic input to both shaders.
            for (int y = 0; y < OH; y++)
                for (int x = 0; x < OW; x++) {
                    uint8_t* p = gm + (y * OW + x) * 4;
                    uint32_t v = x < max_code ? x : max_code;
                    uint32_t word = ten_bit ? (3u << 30) | (v << 20) | (v << 10) | v : 0xff000000u | v * 0x010101;
                    if (pattern >= PATCH) memcpy(p, patch, sizeof patches[0]);
                    else memcpy(p, &word, sizeof word);
                }
            CK(vkResetCommandPool(dev, cp, 0));
            CK(vkBeginCommandBuffer(cb, &cbbi));
            if (pattern == PATCH && ten_bit) barrier(cb, source.img, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
            vkCmdCopyBufferToImage(cb, buf, source.img, VK_IMAGE_LAYOUT_GENERAL, 1, &c1);
            barrier(cb, source.img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL);
            CK(vkEndCommandBuffer(cb));
            CK(vkQueueSubmit(q, 1, &si, 0));
            CK(vkQueueWaitIdle(q));
        }
        for (int pass = 1; pass <= 2; pass++)
        for (unsigned k = 0; k < sizeof levels / sizeof *levels; k++) {
            float gamma = levels[k];
            if (pass == 1) fsr_rcas_consts(cr, OW, OH, 0.2f, gamma);
            else display_gamma_consts(cr, OW, OH, gamma);
            CK(vkResetCommandPool(dev, cp, 0));
            CK(vkBeginCommandBuffer(cb, &cbbi));
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipe[pass]);
            vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pl, 0, 1, &ds[1], 0, 0);
            vkCmdPushConstants(cb, pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, 48, cr);
            vkCmdDispatch(cb, (OW + 7) / 8, (OH + 7) / 8, 1);
            barrier(cb, out.img, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL);
            vkCmdCopyImageToBuffer(cb, out.img, VK_IMAGE_LAYOUT_GENERAL, buf, 1, &c2);
            CK(vkEndCommandBuffer(cb));
            CK(vkQueueSubmit(q, 1, &si, 0));
            CK(vkQueueWaitIdle(q));
            if (pattern != CARD) {
                printf("%s ", pass == 1 ? "RCAS" : "standalone");
                bad += pattern == RAMP ? check_ramp(go, OW, OH, gamma) : check_light(go, OW, gamma, patch);
                continue;
            }
            int errors = 0;
            for (int i = 0; i < OW * OH * 4; i++) {
                float x = pass == 1 ? rc[i] : easu[i];
                int code = channel(go, i);
                float scale = max_code / 255.f;
                if (i % 4 == 3) errors += code != max_code;
                else if (gamma == 1) errors += code != lroundf(max_code * x);
                else if (pass == 2) errors += fabsf(code - scale * gamma_ref(x, gamma)) > 1;
                else {
                    // Bound the unrounded RCAS input from neutral readback.
                    // Include half a binary16 ULP for conversion before UNORM.
                    const float radius = 0.5f / max_code + 1.0f / 4096;
                    float a = gamma_ref(satf(x - radius), gamma);
                    float b = gamma_ref(satf(x + radius), gamma);
                    errors += code < scale * fminf(a, b) - 1 || code > scale * fmaxf(a, b) + 1;
                }
            }
            printf("%s gamma %.2f: %d mismatches\n", pass == 1 ? "RCAS" : "standalone", gamma, errors);
            bad += errors;
        }
    }
    if (source.img != mid.img) {
        vkDestroyImageView(dev, source.view, NULL);
        vkDestroyImage(dev, source.img, NULL);
        vkFreeMemory(dev, source.mem, NULL);
    }
    return maxd < 0.01 && !bad ? 0 : 1;
}
