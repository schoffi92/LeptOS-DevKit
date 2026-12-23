// hello.cc - V8 in a LeptOS program of yours: run some JavaScript, print the
// result, and call back into C++.
//
//   cd ports/v8 && leptos-c++ -O2 -I dist/include -o hello examples/hello.cc dist/lib/libv8.a
//   hello 'let n = 6; native.twice(n * 7)'
#include <cstdio>
#include <cstring>
#include <memory>

#include "libplatform/libplatform.h"
#include "v8.h"

// LeptOS starts a program on 16 KiB of stack; V8 wants about 1 MiB and more.
extern "C" const size_t posix_stack_size = 8 * 1024 * 1024;

static void Twice(const v8::FunctionCallbackInfo<v8::Value>& info) {
  v8::Isolate* isolate = info.GetIsolate();
  double x = info.Length() > 0 ? info[0]->NumberValue(isolate->GetCurrentContext()).FromMaybe(0) : 0;
  info.GetReturnValue().Set(v8::Number::New(isolate, 2 * x));
}

int main(int argc, char* argv[]) {
  const char* source = argc > 1 ? argv[1] : "`V8 ${version()} says: ` + native.twice(21)";

  // Jitless is how this V8 is built (lite mode); saying so does no harm.
  v8::V8::SetFlagsFromString("--jitless");
  v8::V8::InitializeICUDefaultLocation(argv[0]);
  v8::V8::InitializeExternalStartupData(argv[0]);
  std::unique_ptr<v8::Platform> platform = v8::platform::NewDefaultPlatform();
  v8::V8::InitializePlatform(platform.get());
  v8::V8::Initialize();

  v8::Isolate::CreateParams params;
  params.array_buffer_allocator = v8::ArrayBuffer::Allocator::NewDefaultAllocator();
  v8::Isolate* isolate = v8::Isolate::New(params);
  int status = 0;
  {
    v8::Isolate::Scope isolate_scope(isolate);
    v8::HandleScope handle_scope(isolate);

    // A global "native" object with twice(), and version().
    v8::Local<v8::ObjectTemplate> global = v8::ObjectTemplate::New(isolate);
    v8::Local<v8::ObjectTemplate> native = v8::ObjectTemplate::New(isolate);
    native->Set(isolate, "twice", v8::FunctionTemplate::New(isolate, Twice));
    global->Set(isolate, "native", native);
    global->Set(isolate, "version",
                v8::FunctionTemplate::New(isolate, [](const v8::FunctionCallbackInfo<v8::Value>& info) {
                  info.GetReturnValue().Set(
                      v8::String::NewFromUtf8(info.GetIsolate(), v8::V8::GetVersion()).ToLocalChecked());
                }));

    v8::Local<v8::Context> context = v8::Context::New(isolate, nullptr, global);
    v8::Context::Scope context_scope(context);
    v8::TryCatch try_catch(isolate);

    v8::Local<v8::String> code = v8::String::NewFromUtf8(isolate, source).ToLocalChecked();
    v8::Local<v8::Script> script;
    v8::Local<v8::Value> result;
    if (v8::Script::Compile(context, code).ToLocal(&script) && script->Run(context).ToLocal(&result)) {
      v8::String::Utf8Value text(isolate, result);
      std::printf("%s\n", *text ? *text : "(not a string)");
    } else {
      v8::String::Utf8Value error(isolate, try_catch.Exception());
      std::fprintf(stderr, "error: %s\n", *error ? *error : "(unknown)");
      status = 1;
    }
  }
  isolate->Dispose();
  v8::V8::Dispose();
  v8::V8::ShutdownPlatform();
  delete params.array_buffer_allocator;
  return status;
}
