// SPDX-License-Identifier: GPL-2.0-or-later
// xlate_vktest: end-to-end check of the GCN -> SPIR-V translator on a real Vulkan device.
// Hand-assembled GCN vertex and pixel shaders (no game code) are translated, drawn into a 4x4
// float target, and the pixels compared with what the GCN programs compute. Exercises: VALU
// math, vertex index, s_load through a guest pointer, s_buffer_load through a V#, interpolation,
// lane masks with s_and_saveexec + s_cbranch_execz (ifs, or the block dispatcher with D1_SHADER_IFS=0), exports.
// Runs on any Vulkan 1.2 device; in a headless box use lavapipe (mesa-vulkan-drivers).
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>

#include "../src/gcn_translate.h"

// ---- tiny GCN assembler
static uint32_t prog[2][128];
static int plen[2];
static int cur;
static int numeric;  // XLATE_NUMERIC selects one of these exact per-pixel checks
static const float expected[][4] = {
    {0}, {1, 1, -1, -1}, {1, 1, -1, -1}, {65504, -65504, 1, -1},
    {0, -0.0f, 0x1p-24f, -0x1p-24f}, {INFINITY, -INFINITY, NAN, 65504},
};

static int export_fmt;  // XLATE_EXPORT=4/5/6 for FP16/UNORM16/SNORM16
#define W(x) (prog[cur][plen[cur]++] = (uint32_t)(x))
static void SOP1(int op, int sd, int s0) { W(0xBE800000u | sd << 16 | op << 8 | s0); }
static void SOP2(int op, int sd, int s0, int s1) { W(0x80000000u | op << 23 | sd << 16 | s1 << 8 | s0); }
static void SOPP(int op, int simm) { W(0xBF800000u | op << 16 | (simm & 0xffff)); }
static void SMRD(int op, int sd, int sbase, int off) { W(0xC0000000u | op << 22 | sd << 15 | (sbase / 2) << 9 | 1 << 8 | off); }
static void VOP1(int op, int vd, int s0) { W(0x7E000000u | vd << 17 | op << 9 | s0); }
static void VOP2(int op, int vd, int s0, int v1) { W((uint32_t)op << 25 | vd << 17 | v1 << 9 | s0); }
static void VOPC(int op, int s0, int v1) { W(0x7C000000u | op << 17 | v1 << 9 | s0); }
static void VOP3(int op, int vd, int s0, int s1, int s2) { W(0xD0000000u | op << 17 | vd); W(s0 | s1 << 9 | s2 << 18); }
static void VINTRP(int op, int vd, int attr, int chan, int vs) { W(0xC8000000u | vd << 18 | op << 16 | attr << 10 | chan << 8 | vs); }
static void DS(int op, int vd, int addr, int off) { W(0xD8000000u | op << 18 | off); W(addr | vd << 24); }
static void EXP(int en, int tgt, int done, int v0, int v1, int v2, int v3) {
    W(0xF8000000u | 1 << 12 | done << 11 | tgt << 4 | en);
    W(v0 | v1 << 8 | v2 << 16 | v3 << 24);
}
enum { V = 256, K0 = 128, K1 = 129, F05 = 240, F1 = 242, FM1 = 243, F2 = 244, F4 = 246, EXEC = 126, VCC = 106 };

static void build(void) {
    // vertex shader: full-screen triangle from the vertex index, param0 from guest memory
    cur = 0;
    VOP2(27, 1, K1, 0);          // v_and_b32 v1, 1, v0
    VOP2(26, 1, K1, 1);          // v_lshlrev_b32 v1, 1, v1   (a shift left and back: wrong shift
    VOP2(22, 1, K1, 1);          // v_lshrrev_b32 v1, 1, v1    directions collapse the triangle)
    VOP2(22, 2, K1, 0);          // v_lshrrev_b32 v2, 1, v0
    VOP1(6, 1, V + 1);           // v_cvt_f32_u32 v1, v1
    VOP1(6, 2, V + 2);           // v_cvt_f32_u32 v2, v2
    VOP3(321, 1, V + 1, F4, FM1);  // v_mad_f32 v1, v1, 4.0, -1.0
    VOP3(321, 2, V + 2, F4, FM1);  // v_mad_f32 v2, v2, 4.0, -1.0
    VOP1(1, 3, K0);              // v_mov_b32 v3, 0
    VOP1(1, 4, F1);              // v_mov_b32 v4, 1.0
    SMRD(2, 4, 0, 0);            // s_load_dwordx4 s[4:7], s[0:1], 0x0
    SOPP(12, 0x7f);              // s_waitcnt
    VOP1(1, 5, 4);               // v_mov_b32 v5..v8, s4..s7
    VOP1(1, 6, 5);
    VOP1(1, 7, 6);
    VOP1(1, 8, 7);
    EXP(15, 12, 1, 1, 2, 3, 4);  // exp pos0
    EXP(15, 32, 0, 5, 6, 7, 8);  // exp param0
    SOPP(1, 0);                  // s_endpgm
    // pixel shader: v0,v1 = ij; v2,v3 = position x,y
    cur = 1;
    if (numeric) {
        if (numeric <= 2) {
            // Register pair, then SGPR pair and signed inline source. Shift
            // counts include the word boundary, sign bit, and 64 (masked to 0).
            if (numeric == 1) {
                VOP1(1, 10, K1); VOP1(1, 11, K0);
                VOP3(353, 12, V+10, K0+32, K0);
                VOP1(1, 11, 255); W(0x80000000u);
                VOP3(355, 16, V+10, K0+63, K0);
            } else {
                SOP1(3, 8, K1); SOP1(3, 9, K0);
                VOP3(353, 12, 8, K0+32, K0);
                VOP3(355, 16, 193, K0+64, K0);
            }
            VOP3(354, 14, V+12, K0+32, K0);
            VOP1(6, 4, V+13); VOP1(6, 5, V+14);
            VOP1(5, 6, V+16); VOP1(5, 7, V+17);
            EXP(15, 0, 1, 4, 5, 6, 7);
        } else {
            static const float input[][4] = {
                {70000, -70000, 1.000732421875f, -1.000732421875f},
                {0, -0.0f, 0x1.cp-24f, -0x1.cp-24f},
                {INFINITY, -INFINITY, NAN, 65504},
            };
            for (int i = 0; i < 4; ++i) {
                uint32_t bits;
                memcpy(&bits, &input[numeric - 3][i], sizeof bits);
                VOP1(1, 8 + i, 255); W(bits);
            }
            VOP2(47, 4, V+8, 9);
            VOP2(47, 5, V+10, 11);
            EXP(15, 0, 1, 4, 5, 0, 0);
            prog[cur][plen[cur]-2] |= 1u << 10;
        }
        SOPP(1, 0);
        return;
    }
    if (getenv("PSTABLE")) { SMRD(2, 4, 0, 0); SOPP(12, 0x7f); }  // s_load_dwordx4 s[4:7], s[0:1] (V# from a table)
    VINTRP(0, 4, 0, 0, 0); VINTRP(1, 4, 0, 0, 1);  // attr0.x..w -> v4..v7
    VINTRP(0, 5, 0, 1, 0); VINTRP(1, 5, 0, 1, 1);
    VINTRP(0, 6, 0, 2, 0); VINTRP(1, 6, 0, 2, 1);
    VINTRP(0, 7, 0, 3, 0); VINTRP(1, 7, 0, 3, 1);
    // quad lane exchange (hand-made gradients): z = x(lane1) - x(lane0) = 1, w = y(3-lane) - y = +-1
    DS(53, 8, 2, 0x8055);        // ds_swizzle_b32 v8, v2 offset:quad(1,1,1,1)
    DS(53, 9, 2, 0x8000);        // ds_swizzle_b32 v9, v2 offset:quad(0,0,0,0)
    VOP2(4, 6, V + 8, 9);        // v_sub_f32 v6, v8, v9
    DS(53, 10, 3, 0x801b);       // ds_swizzle_b32 v10, v3 offset:quad(3,2,1,0)
    VOP2(4, 7, V + 10, 3);       // v_sub_f32 v7, v10, v3
    SMRD(10, 8, 4, 0);           // s_buffer_load_dwordx4 s[8:11], s[4:7], 0x0
    SOPP(12, 0x7f);
    VOP2(8, 4, 8, 4);            // v_mul_f32 v4, s8, v4
    VOPC(4, F1, 2);              // v_cmp_gt_f32 vcc, 1.0, v2   (pixel x < 1: splits every 2x2 quad)
    SOP1(36, 12, VCC);           // s_and_saveexec_b64 s[12:13], vcc
    SOPP(8, 6);                  // s_cbranch_execz +6
    VOP1(1, 5, F4);              // v_mov_b32 v5, 4.0
    VOPC(4, F1, 3);              // v_cmp_gt_f32 vcc, 1.0, v3   (pixel y < 1)
    SOP1(36, 16, VCC);           // s_and_saveexec_b64 s[16:17], vcc
    SOPP(8, 1);                  // s_cbranch_execz +1          (an if inside the if)
    VOP1(1, 5, F2);              // v_mov_b32 v5, 2.0
    SOP1(4, EXEC, 16);           // s_mov_b64 exec, s[16:17]
    SOP1(4, EXEC, 12);           // s_mov_b64 exec, s[12:13]
    SOPP(8, 1);                  // s_cbranch_execz +1          (and one after it, never taken)
    VOP1(1, 9, F4);              // v_mov_b32 v9, 4.0
    // alpha test as Destiny compiles it: rows 2 and 3 are killed, an export to mrt1 runs in whole
    // quad mode first, and only the final export's exec decides which pixels survive
    SOP1(4, 14, EXEC);           // s_mov_b64 s[14:15], exec
    VOPC(1, F2, 3);              // v_cmp_lt_f32 vcc, 2.0, v3
    SOP2(19, 14, 14, VCC);       // s_andn2_b64 s[14:15], s[14:15], vcc
    SOP2(15, EXEC, EXEC, 14);    // s_and_b64 exec, exec, s[14:15]
    SOP1(10, EXEC, EXEC);        // s_wqm_b64 exec, exec
    EXP(15, 1, 0, 4, 5, 6, 7);   // exp mrt1 (helper lanes on)
    SOP1(4, EXEC, 14);           // s_mov_b64 exec, s[14:15]
    VOPC(0x14, F2, 3);           // v_cmpx_gt_f32 vcc, 2.0, v3   (old-style kill on the same rows)
    if (export_fmt) {
        // One pair comes from VALU, the other is already packed. This catches
        // matching but wrong pack/unpack operations that would cancel each other.
        VOP1(1, 10, FM1);
        VOP2(export_fmt == 4 ? 47 : export_fmt == 5 ? 46 : 45, 11, F05, 10);
        VOP1(1, 12, 255);
        W(export_fmt == 4 ? 0x3c003800u : export_fmt == 5 ? 0xffff8000u : 0x80014000u);
        EXP(15, 0, 1, 11, 12, 0, 0);
        prog[cur][plen[cur]-2] |= 1u << 10; // COMPR
    } else {
        EXP(15, 0, 1, 4, 5, 6, 7);
    }
    SOPP(1, 0);
}

#define CK(x) do { VkResult r_ = (x); if (r_) { fprintf(stderr, "%s: %d\n", #x, r_); exit(1); } } while (0)

static uint32_t find_mem(VkPhysicalDevice pd, uint32_t bits, VkMemoryPropertyFlags want) {
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(pd, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; i++)
        if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & want) == want) return i;
    fprintf(stderr, "no memory type\n");
    exit(1);
}

static GcnFlat g_flat[2][GCN_MAX_FLAT];
static int g_nflat[2];
static int opt_flatten(void) { return getenv("D1_NO_FLATTEN") == NULL; }
static int opt_direct_flat(void) { return opt_flatten() && getenv("D1_NO_DIRECT_FLAT") == NULL; }
static int opt_direct_vsharp(void) { return getenv("D1_NO_DIRECT_VSHARP") == NULL; }

static VkShaderModule module(VkDevice dev, int stage, const uint32_t* code, int n) {
    GcnShaderIn in = {.stage = stage, .code = code, .code_dwords = (size_t)n, .ps_input_ena = 0x302,
                      .ps_col_format = stage == GCN_STAGE_PS ? (uint32_t)export_fmt : 0,
                      .flatten = opt_flatten(), .direct_flat = opt_direct_flat(),
                      .direct_vsharp = opt_direct_vsharp()};
    GcnShaderOut out;
    if (gcn_translate(&in, &out) || out.unsupported) {
        fprintf(stderr, "translate failed: %s %s\n", out.error, out.unsupported_list);
        exit(1);
    }
    if (getenv("DUMP")) {
        FILE* f = fopen(stage ? "/tmp/test_ps.spv" : "/tmp/test_vs.spv", "wb");
        fwrite(out.spirv, 4, out.spirv_words, f);
        fclose(f);
    }
    if (stage <= 1) { memcpy(g_flat[stage], out.flat, sizeof out.flat); g_nflat[stage] = out.nflat; }
    if (in.flatten) printf("stage %d: %d flattened loads, %d left in memory (direct_flat=%d direct_vsharp=%d)\n",
                           stage, out.nflat, out.unflat_loads, in.direct_flat, in.direct_vsharp);
    VkShaderModuleCreateInfo ci = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, 0, 0, out.spirv_words * 4, out.spirv};
    VkShaderModule m;
    CK(vkCreateShaderModule(dev, &ci, 0, &m));
    gcn_translate_free(&out);
    return m;
}

static int compile_capture(VkDevice dev, const char* dir);

int main(int argc, char** argv) {
    if (getenv("XLATE_EXPORT")) {
        export_fmt = atoi(getenv("XLATE_EXPORT"));
        if (export_fmt < 4 || export_fmt > 6) return 2;
    }
    if (getenv("XLATE_NUMERIC")) {
        numeric = atoi(getenv("XLATE_NUMERIC"));
        if (numeric < 1 || (size_t)numeric >= sizeof expected / sizeof *expected) return 2;
        export_fmt = numeric >= 3 ? 4 : 0;
    }
    build();
    VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO, 0, "xlate_vktest", 1, "d1native", 1, VK_API_VERSION_1_2};
    VkInstanceCreateInfo ici = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, 0, 0, &ai};
    VkInstance inst;
    CK(vkCreateInstance(&ici, 0, &inst));
    uint32_t npd = 1;
    VkPhysicalDevice pd;
    vkEnumeratePhysicalDevices(inst, &npd, &pd);
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(pd, &props);
    printf("device: %s\n", props.deviceName);

    float prio = 1;
    VkDeviceQueueCreateInfo qci = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, 0, 0, 0, 1, &prio};
    VkPhysicalDeviceVulkan12Features f12 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, .bufferDeviceAddress = 1};
    VkPhysicalDeviceFeatures2 f2 = {.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &f12};
    f2.features.shaderInt64 = 1;
    f2.features.shaderImageGatherExtended = 1;
    VkDeviceCreateInfo dci = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &f2, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qci};
    VkDevice dev;
    CK(vkCreateDevice(pd, &dci, 0, &dev));
    VkQueue q;
    vkGetDeviceQueue(dev, 0, 0, &q);
    if (argc > 1) return compile_capture(dev, argv[1]);

    // "guest memory": one 32 KiB buffer:
    //   [0x0000..0x0fff] = guest VA 0x1000 (page 0): vsdata, PSTABLE V#, flat blocks
    //   [0x4000..0x4fff] = guest VA 0x5000 (page 1): psdata (0x4000) and zero trap (0x4800)
    //   [0x6000..0x7fff] = GPU page table
    VkBufferCreateInfo bci = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, 0, 0, 32768,
                              VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT};
    VkBuffer gbuf;
    CK(vkCreateBuffer(dev, &bci, 0, &gbuf));
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(dev, gbuf, &mr);
    VkMemoryAllocateFlagsInfo afi = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, 0, VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT};
    VkMemoryAllocateInfo mai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &afi, mr.size,
                                find_mem(pd, mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
    VkDeviceMemory gmem;
    CK(vkAllocateMemory(dev, &mai, 0, &gmem));
    CK(vkBindBufferMemory(dev, gbuf, gmem, 0));
    float* g;
    CK(vkMapMemory(dev, gmem, 0, 32768, 0, (void**)&g));
    memset(g, 0, 32768);
    float vsdata[4] = {0.25f, 0.5f, 0.75f, 1.0f}, psdata[4] = {2, 2, 2, 1};
    memcpy(g, vsdata, 16);
    memcpy((char*)g + 0x4000, psdata, 16);
    VkBufferDeviceAddressInfo bai = {VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, 0, gbuf};
    uint64_t gaddr = vkGetBufferDeviceAddress(dev, &bai);

    // render target 4x4 RGBA32F + readback buffer
    VkImageCreateInfo imci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, 0, 0, VK_IMAGE_TYPE_2D, VK_FORMAT_R32G32B32A32_SFLOAT,
                              {4, 4, 1}, 1, 1, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_TILING_OPTIMAL,
                              VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
    VkImage img;
    CK(vkCreateImage(dev, &imci, 0, &img));
    vkGetImageMemoryRequirements(dev, img, &mr);
    VkMemoryAllocateInfo imai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, 0, mr.size, find_mem(pd, mr.memoryTypeBits, 0)};
    VkDeviceMemory imem;
    CK(vkAllocateMemory(dev, &imai, 0, &imem));
    CK(vkBindImageMemory(dev, img, imem, 0));
    VkImageViewCreateInfo vci = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, 0, 0, img, VK_IMAGE_VIEW_TYPE_2D,
                                 VK_FORMAT_R32G32B32A32_SFLOAT, {0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    VkImageView view;
    CK(vkCreateImageView(dev, &vci, 0, &view));
    VkBufferCreateInfo rbci = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, 0, 0, 256, VK_BUFFER_USAGE_TRANSFER_DST_BIT};
    VkBuffer rb;
    CK(vkCreateBuffer(dev, &rbci, 0, &rb));
    vkGetBufferMemoryRequirements(dev, rb, &mr);
    VkMemoryAllocateInfo rmai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, 0, mr.size,
                                 find_mem(pd, mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)};
    VkDeviceMemory rmem;
    CK(vkAllocateMemory(dev, &rmai, 0, &rmem));
    CK(vkBindBufferMemory(dev, rb, rmem, 0));

    VkAttachmentDescription att = {0, VK_FORMAT_R32G32B32A32_SFLOAT, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR,
                                   VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE,
                                   VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL};
    // The helper-lane test exports MRT1 while only MRT0 is read back.
    VkAttachmentReference aref[2] = {{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},
                                     {VK_ATTACHMENT_UNUSED, VK_IMAGE_LAYOUT_UNDEFINED}};
    VkSubpassDescription sp = {0, VK_PIPELINE_BIND_POINT_GRAPHICS, 0, 0, 2, aref};
    // Make the color writes and final layout transition visible to the
    // transfer that reads the rendered pixels back for comparison.
    VkSubpassDependency readback = {0, VK_SUBPASS_EXTERNAL,
        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, 0};
    VkRenderPassCreateInfo rpci = {VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, 0, 0, 1, &att, 1, &sp, 1, &readback};
    VkRenderPass rp;
    CK(vkCreateRenderPass(dev, &rpci, 0, &rp));
    VkFramebufferCreateInfo fbci = {VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, 0, 0, rp, 1, &view, 4, 4, 1};
    VkFramebuffer fb;
    CK(vkCreateFramebuffer(dev, &fbci, 0, &fb));

    VkPushConstantRange pcr = {VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, GCN_PUSH_SIZE};
    VkPipelineLayoutCreateInfo plci = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, 0, 0, 0, 0, 1, &pcr};
    VkPipelineLayout pl;
    CK(vkCreatePipelineLayout(dev, &plci, 0, &pl));
    VkPipelineShaderStageCreateInfo st[2] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, 0, 0, VK_SHADER_STAGE_VERTEX_BIT, module(dev, GCN_STAGE_VS, prog[0], plen[0]), "main"},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, 0, 0, VK_SHADER_STAGE_FRAGMENT_BIT, module(dev, GCN_STAGE_PS, prog[1], plen[1]), "main"},
    };
    VkPipelineVertexInputStateCreateInfo vis = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ias = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, 0, 0, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkViewport vp = {0, 0, 4, 4, 0, 1};
    VkRect2D sc = {{0, 0}, {4, 4}};
    VkPipelineViewportStateCreateInfo vps = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, 0, 0, 1, &vp, 1, &sc};
    VkPipelineRasterizationStateCreateInfo rs = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1};
    VkPipelineMultisampleStateCreateInfo ms = {.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
    VkPipelineColorBlendAttachmentState cba[2] = {{.colorWriteMask = 15}, {.colorWriteMask = 15}};
    VkPipelineColorBlendStateCreateInfo cbs = {.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 2, .pAttachments = cba};
    VkGraphicsPipelineCreateInfo gpci = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .stageCount = 2, .pStages = st,
                                         .pVertexInputState = &vis, .pInputAssemblyState = &ias, .pViewportState = &vps,
                                         .pRasterizationState = &rs, .pMultisampleState = &ms, .pColorBlendState = &cbs,
                                         .layout = pl, .renderPass = rp};
    VkPipeline pipe;
    CK(vkCreateGraphicsPipelines(dev, 0, 1, &gpci, 0, &pipe));

    VkCommandPoolCreateInfo cpci = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, 0, 0, 0};
    VkCommandPool cp;
    CK(vkCreateCommandPool(dev, &cpci, 0, &cp));
    VkCommandBufferAllocateInfo cbai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, 0, cp, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
    VkCommandBuffer cb;
    CK(vkAllocateCommandBuffers(dev, &cbai, &cb));
    VkCommandBufferBeginInfo cbbi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    CK(vkBeginCommandBuffer(cb, &cbbi));
    VkClearValue clear = {{{-1, -1, -1, -1}}};
    VkRenderPassBeginInfo rpbi = {VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, 0, rp, fb, {{0, 0}, {4, 4}}, 1, &clear};
    vkCmdBeginRenderPass(cb, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    uint8_t push[GCN_PUSH_SIZE] = {0};
    // page table at guest buffer offset 0x6000: device = guest + table[guest >> 14]
    uint64_t* table = (uint64_t*)((char*)g + 0x6000);
    memset(table, 0, 8192);
    table[0] = gaddr - 0x1000;  // page 0: guest 0x1000 = buffer start
    uint64_t ps_dev = gaddr + 0x4000;
    int direct_vsharp = opt_direct_vsharp() && ps_dev + 16 < (1ull << 47);
    uint32_t vsharp[4] = {0x5000, 0, 16, 0};
    if (direct_vsharp) {
        // Point page 1 at zeros (0x4800) so only a genuine direct-BDA load reads psdata (2.0f).
        table[1] = (gaddr + 0x4800) - 0x5000;
        vsharp[0] = (uint32_t)ps_dev;
        vsharp[1] = (uint32_t)((ps_dev >> 32) & 0x7fffu) | 0x8000u;
    } else {
        table[1] = ps_dev - 0x5000;  // page 1: guest 0x5000 = buffer offset 0x4000
    }
    uint64_t table_addr = gaddr + 0x6000;
    memcpy(push, &table_addr, 8);
    uint32_t vs_user[2] = {0x1000, 0};
    uint32_t ps_user[8] = {0, 0, 0, 0, vsharp[0], vsharp[1], vsharp[2], vsharp[3]};  // s[4:7] = V# for psdata
    if (getenv("PSTABLE")) {  // the V# comes from a table at guest 0x1020 instead
        memcpy((char*)g + 0x20, vsharp, 16);
        memset(ps_user, 0, sizeof ps_user);
        ps_user[0] = 0x1020;
    }
    memcpy(push + GCN_PUSH_VS_USER, vs_user, sizeof vs_user);
    memcpy(push + GCN_PUSH_PS_USER, ps_user, sizeof ps_user);
    // flattened loads: fill each stage's block as the renderer does (single-level refs here)
    int direct_flat = opt_direct_flat();
    for (int st_ = 0; st_ < 2; st_++) {
        const uint32_t* user = st_ ? ps_user : vs_user;
        uint64_t blk = 0x1000 + 1024 + st_ * 256;  // guest address of the block
        uint32_t* bp = (uint32_t*)((char*)g + (blk - 0x1000));
        for (int i = 0; i < g_nflat[st_]; i++) {
            const GcnFlat* f = &g_flat[st_][i];
            uint64_t p = user[f->ref.user] | (uint64_t)(user[f->ref.user + 1] & 0xff) << 32;
            uint64_t a = p + f->ref.offs[f->ref.nlevels - 1];
            memcpy(bp + f->at, (char*)g + (a - 0x1000), f->dwords * 4);
        }
        uint64_t blk_push = direct_flat ? (gaddr + (blk - 0x1000)) : blk;
        if (g_nflat[st_]) memcpy(push + (st_ ? GCN_PUSH_PS_FLAT : GCN_PUSH_VS_FLAT), &blk_push, 8);
    }
    vkCmdPushConstants(cb, pl, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, GCN_PUSH_SIZE, push);
    vkCmdDraw(cb, 3, 1, 0, 0);
    vkCmdEndRenderPass(cb);
    VkBufferImageCopy reg = {0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {4, 4, 1}};
    vkCmdCopyImageToBuffer(cb, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb, 1, &reg);
    CK(vkEndCommandBuffer(cb));
    VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, 0, 0, 0, 0, 1, &cb};
    CK(vkQueueSubmit(q, 1, &si, 0));
    CK(vkQueueWaitIdle(q));

    float* px;
    CK(vkMapMemory(dev, rmem, 0, 256, 0, (void**)&px));
    int bad = 0;
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            float* p = px + (y * 4 + x) * 4;
            float want[4] = {0.5f, x >= 1 ? 0.5f : y < 1 ? 2.0f : 4.0f, 1.0f, y % 2 ? -1.0f : 1.0f};
            if (export_fmt) {
                want[0] = want[2] = export_fmt == 4 ? 0.5f :
                    export_fmt == 5 ? 32768.0f / 65535.0f : 16384.0f / 32767.0f;
                want[1] = export_fmt == 5 ? 0 : -1;
                want[3] = export_fmt == 6 ? -1 : 1;
            }
            if (y >= 2) for (int c = 0; c < 4; c++) want[c] = -1;  // discarded: the clear colour stays
            int ok = 1;
            for (int c = 0; c < 4; c++) {
                if (!numeric) ok &= fabsf(p[c] - want[c]) < 1e-5f;
                else {
                    float v = expected[numeric][c];
                    ok &= isnan(v) ? isnan(p[c]) : !memcmp(&p[c], &v, sizeof v);
                }
            }
            bad += !ok;
            printf(" (%.2f %.2f %.2f %.2f)%s", p[0], p[1], p[2], p[3], ok ? "" : "!");
        }
        printf("\n");
    }
    printf(bad ? "FAIL: %d pixels wrong\n" : "PASS: all 16 pixels match the GCN programs\n", bad);
    return bad != 0;
}

// ---- compile every shader of a capture into a pipeline (driver-side check)
#include <dirent.h>

static uint32_t* loadf(const char* path, size_t* nd) {
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint32_t* b = calloc(1, (size_t)n + 8);
    if (fread(b, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(b); return NULL; }
    fclose(f);
    *nd = (size_t)n / 4;
    return b;
}

static int compile_capture(VkDevice dev, const char* dir) {
    char sdir[4096];
    snprintf(sdir, sizeof sdir, "%s/shaders", dir);
    DIR* d = opendir(sdir);
    if (!d) { perror(sdir); return 1; }
    // partners: the hand-assembled test shaders
    VkShaderModule vs_partner = module(dev, GCN_STAGE_VS, prog[0], plen[0]);
    VkShaderModule ps_partner = module(dev, GCN_STAGE_PS, prog[1], plen[1]);
    VkAttachmentDescription att[8];
    VkAttachmentReference aref[8];
    for (int i = 0; i < 8; i++) {
        att[i] = (VkAttachmentDescription){0, VK_FORMAT_R16G16B16A16_SFLOAT, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                                           VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE,
                                           VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL};
        aref[i] = (VkAttachmentReference){i, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    }
    VkSubpassDescription sp = {0, VK_PIPELINE_BIND_POINT_GRAPHICS, 0, 0, 8, aref};
    VkRenderPassCreateInfo rpci = {VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, 0, 0, 8, att, 1, &sp};
    VkRenderPass rp;
    CK(vkCreateRenderPass(dev, &rpci, 0, &rp));
    // one layout with every binding the translator can use
    VkDescriptorSetLayoutBinding b[2 * GCN_MAX_RES];
    for (int i = 0; i < GCN_MAX_RES; i++) {
        b[i] = (VkDescriptorSetLayoutBinding){i, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_ALL_GRAPHICS};
        b[GCN_MAX_RES + i] = (VkDescriptorSetLayoutBinding){GCN_MAX_RES + i, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_ALL_GRAPHICS};
    }
    VkDescriptorSetLayoutCreateInfo dlci = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, 0, 0, 2 * GCN_MAX_RES, b};
    VkDescriptorSetLayout dsl;
    CK(vkCreateDescriptorSetLayout(dev, &dlci, 0, &dsl));
    VkPushConstantRange pcr = {VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, GCN_PUSH_SIZE};
    VkPipelineLayoutCreateInfo plci = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, 0, 0, 1, &dsl, 1, &pcr};
    VkPipelineLayout pl;
    CK(vkCreatePipelineLayout(dev, &plci, 0, &pl));
    int n = 0, okc = 0;
    struct dirent* e;
    while ((e = readdir(d))) {
        int ps = !strncmp(e->d_name, "PS_", 3), vs = !strncmp(e->d_name, "VS_", 3);
        if (!ps && !vs) continue;
        char p[8192];
        snprintf(p, sizeof p, "%s/%s", sdir, e->d_name);
        size_t nd = 0;
        uint32_t* code = loadf(p, &nd);
        if (!code) continue;
        GcnShaderIn in = {.stage = ps ? GCN_STAGE_PS : GCN_STAGE_VS, .code = code, .code_dwords = nd, .ps_input_ena = 0x302,
                          .direct_vsharp = opt_direct_vsharp()};
        GcnShaderOut out;
        n++;
        if (gcn_translate(&in, &out)) { printf("%s: translate failed\n", e->d_name); free(code); continue; }
        VkShaderModuleCreateInfo ci = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, 0, 0, out.spirv_words * 4, out.spirv};
        VkShaderModule m;
        CK(vkCreateShaderModule(dev, &ci, 0, &m));
        VkPipelineShaderStageCreateInfo st[2] = {
            {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, 0, 0, VK_SHADER_STAGE_VERTEX_BIT, vs ? m : vs_partner, "main"},
            {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, 0, 0, VK_SHADER_STAGE_FRAGMENT_BIT, ps ? m : ps_partner, "main"},
        };
        VkPipelineVertexInputStateCreateInfo vis = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo ias = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, 0, 0, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
        VkViewport vp = {0, 0, 4, 4, 0, 1};
        VkRect2D sc = {{0, 0}, {4, 4}};
        VkPipelineViewportStateCreateInfo vps = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, 0, 0, 1, &vp, 1, &sc};
        VkPipelineRasterizationStateCreateInfo rs = {.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .lineWidth = 1};
        VkPipelineMultisampleStateCreateInfo ms = {.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = 1};
        VkPipelineColorBlendAttachmentState cba[8] = {{.colorWriteMask = 15}, {.colorWriteMask = 15}, {.colorWriteMask = 15}, {.colorWriteMask = 15},
                                                      {.colorWriteMask = 15}, {.colorWriteMask = 15}, {.colorWriteMask = 15}, {.colorWriteMask = 15}};
        VkPipelineColorBlendStateCreateInfo cbs = {.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 8, .pAttachments = cba};
        VkPipelineDepthStencilStateCreateInfo dss = {.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        VkGraphicsPipelineCreateInfo gpci = {.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .stageCount = 2, .pStages = st,
                                             .pVertexInputState = &vis, .pInputAssemblyState = &ias, .pViewportState = &vps,
                                             .pRasterizationState = &rs, .pMultisampleState = &ms, .pDepthStencilState = &dss,
                                             .pColorBlendState = &cbs, .layout = pl, .renderPass = rp};
        VkPipeline pipe;
        VkResult r = vkCreateGraphicsPipelines(dev, 0, 1, &gpci, 0, &pipe);
        if (r == VK_SUCCESS) { okc++; vkDestroyPipeline(dev, pipe, 0); }
        else printf("%s: pipeline creation failed (%d)\n", e->d_name, r);
        vkDestroyShaderModule(dev, m, 0);
        gcn_translate_free(&out);
        free(code);
    }
    closedir(d);
    printf("%d of %d shaders compiled into pipelines\n", okc, n);
    return okc != n;
}
