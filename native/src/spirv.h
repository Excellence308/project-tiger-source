// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: a small SPIR-V module builder (our own; no external libraries).
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef uint32_t SpvId;

typedef struct { uint32_t* w; size_t n, cap; } SpvWords;

typedef struct {
    SpvId next_id;
    SpvWords caps, exts, imports, memmodel, entries, modes, names, decos, globals, funcs;
    SpvId glsl;  // GLSL.std.450 import
    // type and constant cache: key words -> id
    struct { uint32_t key[8]; int nkey; SpvId id; } cache[1024];
    int ncache;
} Spv;

void spv_init(Spv* m);
void spv_free(Spv* m);
// The finished module as words; caller frees.
uint32_t* spv_finish(Spv* m, size_t* nwords);
// Append separately emitted function variables and instructions directly to the
// finished module. Both word buffers are borrowed and remain owned by the caller.
uint32_t* spv_finish_function(Spv* m, size_t* nwords, const SpvWords* vars, const SpvWords* body);

SpvId spv_id(Spv* m);
void spv_emit(SpvWords* s, uint32_t op, const uint32_t* operands, int n);
#define SPV_OP(sec, op, ...) spv_emit((sec), (op), (const uint32_t[]){__VA_ARGS__}, \
                                      (int)(sizeof((const uint32_t[]){__VA_ARGS__}) / 4))
void spv_emit0(SpvWords* s, uint32_t op);
void spv_name(Spv* m, SpvId id, const char* name);
void spv_string_op(SpvWords* s, uint32_t op, const uint32_t* pre, int npre, const char* str,
                   const uint32_t* post, int npost);

// types
SpvId spv_void(Spv* m);
SpvId spv_bool(Spv* m);
SpvId spv_uint(Spv* m, int bits);
SpvId spv_int(Spv* m, int bits);
SpvId spv_float(Spv* m, int bits);
SpvId spv_vec(Spv* m, SpvId comp, int n);
SpvId spv_ptr(Spv* m, uint32_t storage, SpvId type);
SpvId spv_func_type0(Spv* m, SpvId ret);
SpvId spv_func_type1(Spv* m, SpvId ret, SpvId p0);
SpvId spv_array(Spv* m, SpvId elem, uint32_t len);
// any other type, cached by its operands (at most 7)
SpvId spv_type(Spv* m, uint32_t op, const uint32_t* ops, int n);

// constants
SpvId spv_const_u32(Spv* m, uint32_t v);
SpvId spv_const_i32(Spv* m, int32_t v);
SpvId spv_const_f32(Spv* m, float v);
SpvId spv_const_u64(Spv* m, uint64_t v);
SpvId spv_const_bool(Spv* m, int v);
SpvId spv_const_composite(Spv* m, SpvId type, const SpvId* parts, int n);

// SPIR-V enumerants used here
enum {
    SpvOpExtension = 10, SpvOpExtInstImport = 11, SpvOpExtInst = 12, SpvOpMemoryModel = 14,
    SpvOpEntryPoint = 15, SpvOpExecutionMode = 16, SpvOpCapability = 17, SpvOpName = 5,
    SpvOpTypeVoid = 19, SpvOpTypeBool = 20, SpvOpTypeInt = 21, SpvOpTypeFloat = 22,
    SpvOpTypeVector = 23, SpvOpTypeImage = 25, SpvOpTypeSampler = 26, SpvOpTypeSampledImage = 27,
    SpvOpTypeArray = 28, SpvOpTypeRuntimeArray = 29, SpvOpTypeStruct = 30, SpvOpTypePointer = 32,
    SpvOpTypeFunction = 33, SpvOpConstantTrue = 41, SpvOpConstantFalse = 42, SpvOpConstant = 43,
    SpvOpConstantComposite = 44, SpvOpFunction = 54, SpvOpFunctionParameter = 55,
    SpvOpFunctionEnd = 56, SpvOpFunctionCall = 57, SpvOpVariable = 59,
    SpvOpLoad = 61, SpvOpStore = 62, SpvOpAccessChain = 65, SpvOpDecorate = 71,
    SpvOpMemberDecorate = 72, SpvOpVectorShuffle = 79, SpvOpCompositeConstruct = 80, SpvOpCompositeExtract = 81,
    SpvOpSampledImage = 86, SpvOpImageSampleImplicitLod = 87, SpvOpImageSampleExplicitLod = 88,
    SpvOpImageSampleDrefImplicitLod = 89, SpvOpImageSampleDrefExplicitLod = 90, SpvOpImageFetch = 95,
    SpvOpImageGather = 96, SpvOpImageDrefGather = 97, SpvOpImageWrite = 99, SpvOpImageQuerySizeLod = 103, SpvOpImageQueryLod = 105,
    SpvOpImageQueryLevels = 106,
    SpvOpConvertFToU = 109, SpvOpConvertFToS = 110, SpvOpConvertSToF = 111, SpvOpConvertUToF = 112,
    SpvOpUConvert = 113, SpvOpSConvert = 114, SpvOpFConvert = 115, SpvOpConvertUToPtr = 120,
    SpvOpBitcast = 124, SpvOpSNegate = 126, SpvOpFNegate = 127, SpvOpIAdd = 128, SpvOpFAdd = 129,
    SpvOpISub = 130, SpvOpFSub = 131, SpvOpIMul = 132, SpvOpFMul = 133, SpvOpUDiv = 134,
    SpvOpFDiv = 136, SpvOpUMod = 137, SpvOpIAddCarry = 149, SpvOpISubBorrow = 150,
    SpvOpUMulExtended = 151, SpvOpSMulExtended = 152,
    SpvOpIsNan = 156, SpvOpIsInf = 157, SpvOpLogicalOr = 166, SpvOpLogicalAnd = 167,
    SpvOpLogicalNot = 168, SpvOpSelect = 169, SpvOpIEqual = 170, SpvOpINotEqual = 171,
    SpvOpUGreaterThan = 172, SpvOpSGreaterThan = 173, SpvOpUGreaterThanEqual = 174,
    SpvOpSGreaterThanEqual = 175, SpvOpULessThan = 176, SpvOpSLessThan = 177,
    SpvOpULessThanEqual = 178, SpvOpSLessThanEqual = 179, SpvOpFOrdEqual = 180,
    SpvOpFUnordEqual = 181, SpvOpFOrdNotEqual = 182, SpvOpFUnordNotEqual = 183,
    SpvOpFOrdLessThan = 184, SpvOpFUnordLessThan = 185, SpvOpFOrdGreaterThan = 186,
    SpvOpFUnordGreaterThan = 187, SpvOpFOrdLessThanEqual = 188, SpvOpFUnordLessThanEqual = 189,
    SpvOpFOrdGreaterThanEqual = 190, SpvOpFUnordGreaterThanEqual = 191,
    SpvOpShiftRightLogical = 194, SpvOpShiftRightArithmetic = 195, SpvOpShiftLeftLogical = 196,
    SpvOpBitwiseOr = 197, SpvOpBitwiseXor = 198, SpvOpBitwiseAnd = 199, SpvOpNot = 200,
    SpvOpBitFieldInsert = 201, SpvOpBitFieldSExtract = 202, SpvOpBitFieldUExtract = 203,
    SpvOpBitReverse = 204, SpvOpBitCount = 205, SpvOpDPdx = 207, SpvOpDPdy = 208,
    SpvOpGroupNonUniformQuadBroadcast = 365, SpvOpGroupNonUniformQuadSwap = 366,
    SpvOpControlBarrier = 224, SpvOpPhi = 245, SpvOpLoopMerge = 246, SpvOpSelectionMerge = 247, SpvOpLabel = 248, SpvOpBranch = 249,
    SpvOpBranchConditional = 250, SpvOpSwitch = 251, SpvOpKill = 252, SpvOpReturn = 253,
    SpvOpReturnValue = 254, SpvOpUnreachable = 255,
};
enum { SpvFunctionControlNone = 0 };
enum { SpvStorageUniformConstant = 0, SpvStorageInput = 1, SpvStorageUniform = 2, SpvStorageOutput = 3, SpvStorageWorkgroup = 4,
       SpvStoragePrivate = 6, SpvStorageFunction = 7, SpvStoragePushConstant = 9,
       SpvStorageStorageBuffer = 12, SpvStoragePhysicalStorageBuffer = 5349 };
enum { SpvDecorationBlock = 2, SpvDecorationArrayStride = 6, SpvDecorationBuiltIn = 11,
       SpvDecorationFlat = 14, SpvDecorationNonWritable = 24, SpvDecorationLocation = 30,
       SpvDecorationBinding = 33, SpvDecorationDescriptorSet = 34, SpvDecorationOffset = 35,
       SpvDecorationNonUniform = 5300 };
enum { SpvBuiltInPosition = 0, SpvBuiltInPointSize = 1, SpvBuiltInClipDistance = 3, SpvBuiltInCullDistance = 4,
       SpvBuiltInWorkgroupId = 26, SpvBuiltInLocalInvocationId = 27, SpvBuiltInFragCoord = 15, SpvBuiltInFrontFacing = 17,
       SpvBuiltInFragDepth = 22, SpvBuiltInSubgroupLocalInvocationId = 41, SpvBuiltInVertexIndex = 42,
       SpvBuiltInInstanceIndex = 43 };
enum { SpvCapabilityShader = 1, SpvCapabilityClipDistance = 32, SpvCapabilityCullDistance = 33,
       SpvCapabilityStorageImageWriteWithoutFormat = 56, SpvCapabilityFloat16 = 9, SpvCapabilityInt64 = 11,
       SpvCapabilityImageGatherExtended = 25, SpvCapabilitySampledCubeArray = 45, SpvCapabilityMinLod = 42,
       SpvCapabilityImageQuery = 50, SpvCapabilitySampled1D = 43, SpvCapabilityGroupNonUniform = 61, SpvCapabilityGroupNonUniformQuad = 68,
       SpvCapabilityPhysicalStorageBufferAddresses = 5347 };
enum { SpvExecutionModelVertex = 0, SpvExecutionModelFragment = 4, SpvExecutionModelGLCompute = 5 };
enum { SpvExecutionModeOriginUpperLeft = 7, SpvExecutionModeDepthReplacing = 12, SpvExecutionModeLocalSize = 17 };
enum { SpvMemoryAccessAligned = 2 };
// GLSL.std.450
enum { GLSLRoundEven = 2, GLSLTrunc = 3, GLSLFAbs = 4, GLSLFloor = 8, GLSLCeil = 9, GLSLFract = 10,
       GLSLSin = 13, GLSLCos = 14, GLSLExp2 = 29, GLSLLog2 = 30, GLSLSqrt = 31, GLSLInverseSqrt = 32,
       GLSLUMin = 38, GLSLSMin = 39, GLSLUMax = 41, GLSLSMax = 42, GLSLFClamp = 43, GLSLFma = 50,
       GLSLFrexpStruct = 52, GLSLLdexp = 53, GLSLPackSnorm2x16 = 56, GLSLPackUnorm2x16 = 57,
       GLSLPackHalf2x16 = 58, GLSLUnpackHalf2x16 = 62, GLSLFindILsb = 73, GLSLFindSMsb = 74,
       GLSLFindUMsb = 75, GLSLNMin = 79, GLSLNMax = 80, GLSLNClamp = 81, GLSLUnpackSnorm2x16 = 60, GLSLUnpackUnorm2x16 = 61 };
