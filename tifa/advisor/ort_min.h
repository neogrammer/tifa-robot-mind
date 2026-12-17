// The little of onnxruntime's C API that her eyes' matcher needs (25 November 2026), so that her library builds
// with no onnxruntime header or library on the machine: the app ships libonnxruntime.so already (her voice's, with
// sherpa-onnx), and look.cpp opens it by name when the matcher is asked for.
//
// onnxruntime's C API is one exported function, OrtGetApiBase(), which hands out a table of function pointers
// (struct OrtApi). The table only ever grows at its end: a function keeps its place for good ("Shipped as version 1
// - DO NOT MODIFY", onnxruntime_c_api.cc), so a place in it is the same in every onnxruntime since 1.0, on every
// platform. The places below are counted from the header itself (onnxruntime_c_api.h, struct OrtApi, as shipped
// with onnxruntime 1.22.2 and with the builds sherpa-onnx's libraries come from), and tests/look_tests.cpp runs
// every one of them against a real onnxruntime when one is at hand.
#pragma once

#include <cstddef>
#include <cstdint>

namespace tifa {
namespace ort {

#if defined(_WIN32)
#define TIFA_ORT_CALL __stdcall
using path_char = wchar_t;  // ORTCHAR_T: a model's path is wide on Windows
#else
#define TIFA_ORT_CALL
using path_char = char;
#endif

struct Status;
struct Env;
struct Session;
struct SessionOptions;
struct RunOptions;
struct Value;
struct MemoryInfo;
struct Allocator;
struct TensorTypeAndShapeInfo;
struct Api;  // the table: only ever looked into by place (at)

struct ApiBase {
  const Api*(TIFA_ORT_CALL* GetApi)(std::uint32_t version);
  const char*(TIFA_ORT_CALL* GetVersionString)();
};
using GetApiBaseFn = const ApiBase*(TIFA_ORT_CALL*)();

// Values of the header's enums.
constexpr int kLogWarning = 2;        // OrtLoggingLevel::ORT_LOGGING_LEVEL_WARNING
constexpr int kLogError = 3;          // ORT_LOGGING_LEVEL_ERROR
constexpr int kEnableAll = 99;        // GraphOptimizationLevel::ORT_ENABLE_ALL
constexpr int kTensorFloat = 1;       // ONNXTensorElementDataType::ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT
constexpr int kArenaAllocator = 1;    // OrtAllocatorType::OrtArenaAllocator
constexpr int kMemTypeDefault = 0;    // OrtMemType::OrtMemTypeDefault

// Each function's place in struct OrtApi, and its type.
enum Place : int {
  kGetErrorMessage = 2,
  kCreateEnv = 3,
  kCreateSession = 7,
  kRun = 9,
  kCreateSessionOptions = 10,
  kSetSessionGraphOptimizationLevel = 23,
  kSetIntraOpNumThreads = 24,
  kSetInterOpNumThreads = 25,
  kSessionGetInputCount = 30,
  kSessionGetOutputCount = 31,
  kSessionGetInputName = 36,
  kSessionGetOutputName = 37,
  kCreateTensorWithDataAsOrtValue = 49,
  kGetTensorMutableData = 51,
  kGetTensorShapeElementCount = 64,
  kGetTensorTypeAndShape = 65,
  kCreateCpuMemoryInfo = 69,
  kAllocatorFree = 76,
  kGetAllocatorWithDefaultOptions = 78,
  kReleaseEnv = 92,
  kReleaseStatus = 93,
  kReleaseMemoryInfo = 94,
  kReleaseSession = 95,
  kReleaseValue = 96,
  kReleaseTensorTypeAndShapeInfo = 99,
  kReleaseSessionOptions = 100,
  kAddSessionConfigEntry = 130,  // (onnxruntime 1.4 and later)
};

using GetErrorMessageFn = const char*(TIFA_ORT_CALL*)(const Status*);
using CreateEnvFn = Status*(TIFA_ORT_CALL*)(int log_level, const char* logid, Env** out);
using CreateSessionFn = Status*(TIFA_ORT_CALL*)(const Env*, const path_char* model_path, const SessionOptions*, Session** out);
using RunFn = Status*(TIFA_ORT_CALL*)(Session*, const RunOptions*, const char* const* input_names, const Value* const* inputs, std::size_t input_len,
                                      const char* const* output_names, std::size_t output_names_len, Value** outputs);
using CreateSessionOptionsFn = Status*(TIFA_ORT_CALL*)(SessionOptions** out);
using SetOptionIntFn = Status*(TIFA_ORT_CALL*)(SessionOptions*, int);  // the optimization level, the thread counts
using SessionGetCountFn = Status*(TIFA_ORT_CALL*)(const Session*, std::size_t* out);
using SessionGetNameFn = Status*(TIFA_ORT_CALL*)(const Session*, std::size_t index, Allocator*, char** value);
using CreateTensorWithDataFn = Status*(TIFA_ORT_CALL*)(const MemoryInfo*, void* data, std::size_t data_bytes, const std::int64_t* shape, std::size_t shape_len,
                                                       int element_type, Value** out);
using GetTensorMutableDataFn = Status*(TIFA_ORT_CALL*)(Value*, void** out);
using GetTensorShapeElementCountFn = Status*(TIFA_ORT_CALL*)(const TensorTypeAndShapeInfo*, std::size_t* out);
using GetTensorTypeAndShapeFn = Status*(TIFA_ORT_CALL*)(const Value*, TensorTypeAndShapeInfo** out);
using CreateCpuMemoryInfoFn = Status*(TIFA_ORT_CALL*)(int allocator_type, int mem_type, MemoryInfo** out);
using AllocatorFreeFn = Status*(TIFA_ORT_CALL*)(Allocator*, void* p);
using GetAllocatorWithDefaultOptionsFn = Status*(TIFA_ORT_CALL*)(Allocator** out);
using AddSessionConfigEntryFn = Status*(TIFA_ORT_CALL*)(SessionOptions*, const char* key, const char* value);
template <class T>
using ReleaseFn = void(TIFA_ORT_CALL*)(T*);

// The function at a place of the table, as the type it has there.
template <class Fn>
inline Fn at(const Api* api, int place) {
  return reinterpret_cast<Fn>(reinterpret_cast<void* const*>(api)[place]);
}

}  // namespace ort
}  // namespace tifa
