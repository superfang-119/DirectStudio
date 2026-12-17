// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

#include <napi.h>

#include <memory>
#include <mutex>
#include <string>

#include "directstudio/studio_mcp_engine.hpp"

namespace {

struct AddonState {
    std::mutex mu;
    std::shared_ptr<directstudio::StudioMcpEngine> engine;
    std::unique_ptr<directstudio::StudioMcpHttpServer> server;
};

AddonState& addon_state() {
    static AddonState* s = new AddonState();
    return *s;
}

std::shared_ptr<directstudio::StudioMcpEngine> ensure_engine_locked(AddonState& st, const std::string& workspace = {}) {
    if (!st.engine) {
        st.engine = std::make_shared<directstudio::StudioMcpEngine>(workspace);
    } else if (!workspace.empty()) {
        st.engine->set_workspace_dir(workspace);
    }
    return st.engine;
}

class CallToolWorker : public Napi::AsyncWorker {
public:
    CallToolWorker(
        Napi::Env env,
        std::shared_ptr<directstudio::StudioMcpEngine> engine,
        std::string tool_name,
        nlohmann::json args)
        : Napi::AsyncWorker(env),
          deferred_(Napi::Promise::Deferred::New(env)),
          engine_(std::move(engine)),
          tool_name_(std::move(tool_name)),
          args_(std::move(args)) {}

    Napi::Promise GetPromise() { return deferred_.Promise(); }

protected:
    void Execute() override {
        try {
            const nlohmann::json out = engine_->call_tool(tool_name_, args_);
            result_json_ = out.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
        } catch (const std::exception& e) {
            SetError(e.what());
        }
    }

    void OnOK() override {
        Napi::HandleScope scope(Env());
        deferred_.Resolve(Napi::String::New(Env(), result_json_));
    }

    void OnError(const Napi::Error& e) override {
        Napi::HandleScope scope(Env());
        deferred_.Reject(e.Value());
    }

private:
    Napi::Promise::Deferred deferred_;
    std::shared_ptr<directstudio::StudioMcpEngine> engine_;
    std::string tool_name_;
    nlohmann::json args_;
    std::string result_json_;
};

Napi::Value InitEngine(const Napi::CallbackInfo& info) {
    Napi::Env env = info.Env();
    std::string ws;
    if (info.Length() >= 1 && info[0].IsString()) {
        ws = info[0].As<Napi::String>().Utf8Value();
    }
    auto& st = addon_state();
    std::lock_guard<std::mutex> lk(st.mu);
    auto eng = ensure_engine_locked(st, ws);
    Napi::Object out = Napi::Object::New(env);
    out.Set("ok", Napi::Boolean::New(env, true));
    out.Set("workspaceDir", Napi::String::New(env, eng->workspace_dir()));
    return out;
}

Napi::Value StartMcpServer(const Napi::CallbackInfo& info) {
    Napi::Env env = info.Env();
    uint16_t port = directstudio::StudioMcpEngine::kDefaultPort;
    if (info.Length() >= 1 && info[0].IsNumber()) {
        const int p = info[0].As<Napi::Number>().Int32Value();
        if (p >= 0 && p <= 65535) port = static_cast<uint16_t>(p);
    }

    auto& st = addon_state();
    std::lock_guard<std::mutex> lk(st.mu);
    auto eng = ensure_engine_locked(st);
    if (!st.server) {
        st.server = std::make_unique<directstudio::StudioMcpHttpServer>(*eng);
    }
    const bool ok = st.server->start(port);
    const uint16_t bound = st.server->port();
    Napi::Object out = Napi::Object::New(env);
    out.Set("ok", Napi::Boolean::New(env, ok));
    out.Set("running", Napi::Boolean::New(env, st.server->is_running()));
    out.Set("port", Napi::Number::New(env, bound));
    out.Set("url", Napi::String::New(env, bound > 0 ? ("http://127.0.0.1:" + std::to_string(bound) + "/mcp") : ""));
    out.Set("toolCount", Napi::Number::New(env, 44));
    return out;
}

Napi::Value StopMcpServer(const Napi::CallbackInfo& info) {
    Napi::Env env = info.Env();
    auto& st = addon_state();
    std::lock_guard<std::mutex> lk(st.mu);
    if (st.server) {
        st.server->stop();
    }
    return Napi::Boolean::New(env, true);
}

Napi::Value GetMcpStatus(const Napi::CallbackInfo& info) {
    Napi::Env env = info.Env();
    auto& st = addon_state();
    std::lock_guard<std::mutex> lk(st.mu);
    const bool running = st.server && st.server->is_running();
    const uint16_t port = st.server ? st.server->port() : 0;
    Napi::Object out = Napi::Object::New(env);
    out.Set("running", Napi::Boolean::New(env, running));
    out.Set("port", Napi::Number::New(env, port));
    out.Set("url", Napi::String::New(env, (running && port > 0) ? ("http://127.0.0.1:" + std::to_string(port) + "/mcp") : ""));
    out.Set("toolCount", Napi::Number::New(env, 44));
    return out;
}

Napi::Value ListToolsJson(const Napi::CallbackInfo& info) {
    return Napi::String::New(info.Env(), directstudio::StudioMcpEngine::all_tool_schemas().dump());
}

Napi::Value CallToolAsync(const Napi::CallbackInfo& info) {
    Napi::Env env = info.Env();
    if (info.Length() < 1 || !info[0].IsString()) {
        Napi::TypeError::New(env, "callToolAsync(name, argsJson?) requires tool name").ThrowAsJavaScriptException();
        return env.Null();
    }
    const std::string name = info[0].As<Napi::String>().Utf8Value();
    nlohmann::json args = nlohmann::json::object();
    if (info.Length() >= 2 && info[1].IsString()) {
        const std::string raw = info[1].As<Napi::String>().Utf8Value();
        if (!raw.empty()) {
            try {
                args = nlohmann::json::parse(raw);
            } catch (const std::exception& e) {
                Napi::Error::New(env, std::string("Invalid JSON args: ") + e.what()).ThrowAsJavaScriptException();
                return env.Null();
            }
        }
    }

    std::shared_ptr<directstudio::StudioMcpEngine> eng;
    {
        auto& st = addon_state();
        std::lock_guard<std::mutex> lk(st.mu);
        eng = ensure_engine_locked(st);
    }

    auto* worker = new CallToolWorker(env, std::move(eng), name, std::move(args));
    Napi::Promise p = worker->GetPromise();
    worker->Queue();
    return p;
}

Napi::Value ShutdownEngine(const Napi::CallbackInfo& info) {
    Napi::Env env = info.Env();
    std::unique_ptr<directstudio::StudioMcpHttpServer> srv;
    std::shared_ptr<directstudio::StudioMcpEngine> eng;
    {
        auto& st = addon_state();
        std::lock_guard<std::mutex> lk(st.mu);
        srv = std::move(st.server);
        eng = std::move(st.engine);
    }
    if (srv) srv->stop();
    if (eng) eng->call_tool("manage_tela_workers", {{"action", "stop_all"}});
    eng.reset();
    return Napi::Boolean::New(env, true);
}

Napi::Object InitAll(Napi::Env env, Napi::Object exports) {
    exports.Set("initEngine", Napi::Function::New(env, InitEngine));
    exports.Set("startMcpServer", Napi::Function::New(env, StartMcpServer));
    exports.Set("stopMcpServer", Napi::Function::New(env, StopMcpServer));
    exports.Set("getMcpStatus", Napi::Function::New(env, GetMcpStatus));
    exports.Set("listToolsJson", Napi::Function::New(env, ListToolsJson));
    exports.Set("callToolAsync", Napi::Function::New(env, CallToolAsync));
    exports.Set("shutdownEngine", Napi::Function::New(env, ShutdownEngine));
    return exports;
}

} // namespace

NODE_API_MODULE(directstudio_core, InitAll)
