// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: a small SPIR-V module builder (our own; no external libraries).
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef uint32_t SpvId;

typedef struct { uint32_t* w; size_t n, cap; } SpvWords;

typedef struct {
    uint32_t key[8];
    uint32_t hash;
    int nkey;
    SpvId id;
} SpvCacheEntry;

typedef struct {
    SpvId next_id;
    SpvWords caps, exts, imports, memmodel, entries, modes, names, decos, globals, funcs;
    SpvId glsl;  // GLSL.std.450 import
    // type and constant cache: key words -> id (open-addressed hash table)
    SpvCacheEntry* cache;
    size_t cache_cap, cache_n;
} Spv;

void spv_init(Spv* m);
void spv_free(Spv* m);
// The finished module as words; caller frees.
uint32_t* spv_finish(Spv* m, size_t* nwords);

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
SpvId spv_runtime_array(Spv* m, SpvId elem);
// any other type, cached by its operands (at most 7)
SpvId spv_type(Spv* m, uint32_t op, const uint32_t* ops, int n);

// constants
SpvId spv_const_u32(Spv* m, uint32_t v);
SpvId spv_const_i32(Spv* m, int32_t v);
SpvId spv_const_f32(Spv* m, float v);
SpvId spv_const_f32_bits(Spv* m, uint32_t bits);
SpvId spv_const_u64(Spv* m, uint64_t v);
SpvId spv_const_bool(Spv* m, int v);
SpvId spv_const_composite(Spv* m, SpvId type, const SpvId* parts, int n);

// GroupNonUniform subgroup helpers
SpvId spv_subgroup_ballot(Spv* m, SpvWords* sec, SpvId v4u_type, SpvId scope_id, SpvId pred);
SpvId spv_subgroup_broadcast_first(Spv* m, SpvWords* sec, SpvId type, SpvId scope_id, SpvId val);
SpvId spv_subgroup_shuffle(Spv* m, SpvWords* sec, SpvId type, SpvId scope_id, SpvId val, SpvId lane);
SpvId spv_subgroup_ballot_bit_count(Spv* m, SpvWords* sec, SpvId u32_type, SpvId scope_id,
                                    uint32_t group_op, SpvId ballot_v4u);
SpvId spv_subgroup_quad_swap(Spv* m, SpvWords* sec, SpvId type, SpvId scope_id, SpvId val, SpvId dir_id);
SpvId spv_subgroup_quad_or(Spv* m, SpvWords* sec, SpvId bool_type, SpvId scope_id, SpvId pred,
                           SpvId dir0_id, SpvId dir1_id);

// SPIR-V enumerants used here
enum {
    SpvOpExtension = 10, SpvOpExtInstImport = 11, SpvOpExtInst = 12, SpvOpMemoryModel = 14,
    SpvOpEntryPoint = 15, SpvOpExecutionMode = 16, SpvOpCapability = 17, SpvOpName = 5,
    SpvOpTypeVoid = 19, SpvOpTypeBool = 20, SpvOpTypeInt = 21, SpvOpTypeFloat = 22,
    SpvOpTypeVector = 23, SpvOpTypeImage = 25, SpvOpTypeSampler = 26, SpvOpTypeSampledImage = 27,
    SpvOpTypeArray = 28, SpvOpTypeRuntimeArray = 29, SpvOpTypeStruct = 30, SpvOpTypePointer = 32,
    SpvOpTypeFunction = 33, SpvOpConstantTrue = 41, SpvOpConstantFalse = 42, SpvOpConstant = 43,
    SpvOpConstantComposite = 44, SpvOpFunction = 54, SpvOpFunctionParameter = 55, SpvOpFunctionEnd = 56,
    SpvOpFunctionCall = 57, SpvOpVariable = 59,
    SpvOpLoad = 61, SpvOpStore = 62, SpvOpAccessChain = 65, SpvOpDecorate = 71,
    SpvOpMemberDecorate = 72, SpvOpVectorShuffle = 79, SpvOpCompositeConstruct = 80, SpvOpCompositeExtract = 81,
    SpvOpSampledImage = 86, SpvOpImageSampleImplicitLod = 87, SpvOpImageSampleExplicitLod = 88,
    SpvOpImageSampleDrefImplicitLod = 89, SpvOpImageSampleDrefExplicitLod = 90, SpvOpImageFetch = 95,
    SpvOpImageGather = 96, SpvOpImageDrefGather = 97, SpvOpImageRead = 98, SpvOpImageWrite = 99,
    SpvOpImageQuerySizeLod = 103, SpvOpImageQueryLod = 105,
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
    SpvOpControlBarrier = 224, SpvOpMemoryBarrier = 225,
    SpvOpGroupNonUniformBroadcast = 337, SpvOpGroupNonUniformBroadcastFirst = 338,
    SpvOpGroupNonUniformBallot = 339, SpvOpGroupNonUniformInverseBallot = 340,
    SpvOpGroupNonUniformBallotBitExtract = 341, SpvOpGroupNonUniformBallotBitCount = 342,
    SpvOpGroupNonUniformBallotFindLSB = 343, SpvOpGroupNonUniformBallotFindMSB = 344,
    SpvOpGroupNonUniformShuffle = 345,
    SpvOpGroupNonUniformQuadBroadcast = 365, SpvOpGroupNonUniformQuadSwap = 366,
    SpvOpPhi = 245, SpvOpLoopMerge = 246, SpvOpSelectionMerge = 247, SpvOpLabel = 248, SpvOpBranch = 249,
    SpvOpBranchConditional = 250, SpvOpSwitch = 251, SpvOpKill = 252, SpvOpReturn = 253,
    SpvOpReturnValue = 254, SpvOpUnreachable = 255,
};
enum { SpvScopeDevice = 1, SpvScopeWorkgroup = 2, SpvScopeSubgroup = 3, SpvScopeInvocation = 4 };
enum { SpvMemorySemanticsAcquireRelease = 0x8, SpvMemorySemanticsUniformMemory = 0x40,
       SpvMemorySemanticsWorkgroupMemory = 0x100, SpvMemorySemanticsImageMemory = 0x800 };
enum { SpvGroupOperationReduce = 0, SpvGroupOperationInclusiveScan = 1, SpvGroupOperationExclusiveScan = 2 };
enum { SpvFunctionControlNone = 0, SpvFunctionControlInline = 1, SpvFunctionControlDontInline = 2 };
enum { SpvStorageUniformConstant = 0, SpvStorageInput = 1, SpvStorageUniform = 2, SpvStorageOutput = 3,
       SpvStorageWorkgroup = 4, SpvStoragePrivate = 6, SpvStorageFunction = 7, SpvStoragePushConstant = 9,
       SpvStorageStorageBuffer = 12, SpvStoragePhysicalStorageBuffer = 5349 };
enum { SpvDecorationBlock = 2, SpvDecorationArrayStride = 6, SpvDecorationBuiltIn = 11,
       SpvDecorationFlat = 14, SpvDecorationNonWritable = 24, SpvDecorationNonReadable = 25,
       SpvDecorationLocation = 30, SpvDecorationComponent = 31, SpvDecorationIndex = 32, SpvDecorationBinding = 33,
       SpvDecorationDescriptorSet = 34, SpvDecorationOffset = 35, SpvDecorationNonUniform = 5300 };
enum { SpvBuiltInPosition = 0, SpvBuiltInPointSize = 1, SpvBuiltInClipDistance = 3, SpvBuiltInLayer = 9,
       SpvBuiltInFragCoord = 15, SpvBuiltInFrontFacing = 17, SpvBuiltInFragDepth = 22,
       SpvBuiltInWorkgroupId = 26, SpvBuiltInLocalInvocationId = 27, SpvBuiltInGlobalInvocationId = 28,
       SpvBuiltInLocalInvocationIndex = 29, SpvBuiltInSubgroupLocalInvocationId = 41, SpvBuiltInVertexIndex = 42,
       SpvBuiltInInstanceIndex = 43 };
enum { SpvCapabilityShader = 1, SpvCapabilityFloat16 = 9, SpvCapabilityInt64 = 11,
       SpvCapabilityImageGatherExtended = 25, SpvCapabilityClipDistance = 32, SpvCapabilitySampled1D = 43,
       SpvCapabilityImage1D = 44, SpvCapabilitySampledCubeArray = 45, SpvCapabilityImageQuery = 50,
       SpvCapabilityStorageImageReadWithoutFormat = 55, SpvCapabilityStorageImageWriteWithoutFormat = 56,
       SpvCapabilityGroupNonUniform = 61, SpvCapabilityGroupNonUniformVote = 62,
       SpvCapabilityGroupNonUniformBallot = 64, SpvCapabilityGroupNonUniformShuffle = 65,
       SpvCapabilityGroupNonUniformQuad = 68, SpvCapabilityShaderLayer = 69,
       SpvCapabilityPhysicalStorageBufferAddresses = 5347 };
enum { SpvExecutionModelVertex = 0, SpvExecutionModelFragment = 4, SpvExecutionModelGLCompute = 5 };
enum { SpvExecutionModeOriginUpperLeft = 7, SpvExecutionModeDepthReplacing = 12, SpvExecutionModeLocalSize = 17 };
enum { SpvMemoryAccessAligned = 2 };
// GLSL.std.450
enum { GLSLRoundEven = 2, GLSLTrunc = 3, GLSLFAbs = 4, GLSLFloor = 8, GLSLCeil = 9, GLSLFract = 10,
       GLSLSin = 13, GLSLCos = 14, GLSLExp2 = 29, GLSLLog2 = 30, GLSLSqrt = 31, GLSLInverseSqrt = 32,
       GLSLUMin = 38, GLSLSMin = 39, GLSLUMax = 41, GLSLSMax = 42, GLSLFClamp = 43, GLSLFma = 50,
       GLSLFrexpStruct = 52, GLSLLdexp = 53, GLSLPackSnorm2x16 = 56, GLSLPackUnorm2x16 = 57,
       GLSLPackHalf2x16 = 58, GLSLUnpackSnorm2x16 = 60, GLSLUnpackUnorm2x16 = 61,
       GLSLUnpackHalf2x16 = 62, GLSLFindILsb = 73, GLSLFindSMsb = 74,
       GLSLFindUMsb = 75, GLSLNMin = 79, GLSLNMax = 80, GLSLNClamp = 81 };
