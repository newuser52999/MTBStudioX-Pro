// How MTB LSR Pro uses a GPU upscaler runtime (the FidelityFX SDK binding on
// Windows), checked with scripted runtimes on any platform:
//  * the backend comes only from the runtime's own provider version name;
//  * a software adapter never uses the runtime;
//  * refusals and unknown names fall back to the CPU path (or fail cleanly);
//  * every created context is destroyed: on shutdown, re-initialise, resize
//    and when the provider is destroyed;
//  * the session's probe reports exactly what the runtime said.
// CPU only: no GPU, SDK or driver is used or claimed.
#include "../Source/Core/mtb_fsr_provider.hpp"
#include "../Source/Core/mtb_graphics_quality_session.hpp"

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using namespace mtb;
using namespace mtb::lsr;

namespace {
int failures = 0;
void check(bool ok, int id, const char* what) {
    if (!ok) { std::fprintf(stderr, "check %d failed: %s\n", id, what); ++failures; }
}

struct Script {
    std::vector<std::string> names;     // one per create(); empty string = refuse
    int creates = 0;
    int destroys = 0;                   // destroy() of a live context
    int live = 0;
    int dispatches = 0;
    bool last_reset = false;
    Resolution2D last_output{};
    bool throw_on_create = false;
};

class ScriptedRuntime final : public GpuUpscalerRuntime {
public:
    explicit ScriptedRuntime(Script& s) : s_(s) {}
    ~ScriptedRuntime() override { destroy(); }
    Result<GpuUpscalerRuntimeInfo> create(const ProviderConfig& cfg) override {
        destroy();
        if (s_.throw_on_create) throw 1;
        const auto i = static_cast<std::size_t>(s_.creates++);
        const std::string name = i < s_.names.size() ? s_.names[i] : s_.names.back();
        if (name.empty())
            return Result<GpuUpscalerRuntimeInfo>::make_error({LsrErrorCode::InitializationFailed, 3, "no provider"});
        s_.last_output = cfg.output_resolution;
        ++s_.live;
        live_ = true;
        return Result<GpuUpscalerRuntimeInfo>::make_value({name, 0x1234});
    }
    Result<void> dispatch(const ProviderConfig&, const FrameDispatchParams& p) override {
        ++s_.dispatches;
        s_.last_reset = p.reset_temporal_history;
        return {};
    }
    void destroy() noexcept override {
        if (!live_) return;
        live_ = false;
        --s_.live;
        ++s_.destroys;
    }
private:
    Script& s_;
    bool live_ = false;
};

ProviderConfig config() {
    ProviderConfig c{};
    c.output_resolution = {1920, 1080};
    c.max_render_resolution = {1920, 1080};
    c.quality_mode = QualityMode::Balanced;
    return c;
}
AdapterProfile amd_apu() {
    AdapterProfile p{};
    p.vendor_id = kVendorIdAmd;
    p.is_uma = true;
    p.supports_shader_model_6_6 = true;
    return p;
}
int dummy_object = 0;
FrameDispatchParams gpu_frame(Resolution2D render, Resolution2D output) {
    FrameDispatchParams f{};
    f.render_resolution = render;
    f.output_resolution = output;
    void* r = &dummy_object;   // opaque handles; the scripted runtime never touches them
    f.resources.command_list = static_cast<decltype(f.resources.command_list)>(r);
    f.resources.unresolved_color = static_cast<decltype(f.resources.unresolved_color)>(r);
    f.resources.depth_buffer = static_cast<decltype(f.resources.depth_buffer)>(r);
    f.resources.motion_vectors = static_cast<decltype(f.resources.motion_vectors)>(r);
    f.resources.output_color = static_cast<decltype(f.resources.output_color)>(r);
    return f;
}
CpuUpscaleHook cpu_hook(int& calls) {
    return [&calls](const ProviderConfig&, const FrameDispatchParams&) { ++calls; return Result<void>{}; };
}
} // namespace

int main() {
    // Version names, as the SDK documents them ("FSR 4.1.2", "FSR 4.1.2 *").
    {
        const auto a = parse_fsr_provider_version("FSR 4.1.2");
        check(a.valid && a.major == 4 && a.minor == 1 && a.patch == 2 && !a.driver_provided, 1, "FSR 4.1.2");
        const auto b = parse_fsr_provider_version("FSR 4.1.2 *");
        check(b.valid && b.driver_provided, 2, "driver-provided star");
        check(parse_fsr_provider_version("fsr 3.1").valid, 3, "two parts, any case");
        // The bare form is what the SDK 2.4.0 runtime returned on Windows CI.
        const auto c = parse_fsr_provider_version("3.1.6");
        check(c.valid && c.major == 3 && c.minor == 1 && c.patch == 6, 9, "bare 3.1.6");
        check(classify_fsr_provider_version("2.3.4") == ActiveUpscaleBackend::FsrEarlierAnalyticalFallback &&
                  classify_fsr_provider_version("4.1.2 *") == ActiveUpscaleBackend::Fsr4_1_2_Ml, 9, "bare names classify");
        for (const char* bad : {"", "FSR", "FSR ", "FSR 4", "FSR 4.", "FSR x.1", "FSR 4.1.2.9", "FSR 4.1.2 extra",
                                "FSR 4.1.2*", "4", "DLSS 4.1.2", "FSR 9999999.1", " FSR 4.1", " 4.1", "v4.1"})
            check(!parse_fsr_provider_version(bad).valid, 4, bad);
        check(classify_fsr_provider_version("FSR 4.0.3") == ActiveUpscaleBackend::Fsr4_1_2_Ml, 5, "4.x is ML");
        check(classify_fsr_provider_version("FSR 3.1.6") == ActiveUpscaleBackend::FsrEarlierAnalyticalFallback, 6, "3.x analytical");
        check(classify_fsr_provider_version("FSR 2.3.4") == ActiveUpscaleBackend::FsrEarlierAnalyticalFallback, 7, "2.x analytical");
        check(classify_fsr_provider_version("FSR 5.0.0") == ActiveUpscaleBackend::None &&
                  classify_fsr_provider_version("FSR 1.0") == ActiveUpscaleBackend::None &&
                  classify_fsr_provider_version("garbage") == ActiveUpscaleBackend::None, 8, "others are None");
    }

    // FSR 4 reported by the runtime: bound, dispatched, destroyed.
    {
        Script s{{"FSR 4.1.2"}};
        int cpu = 0;
        {
            MtbLsrProProvider p(cpu_hook(cpu));
            check(static_cast<bool>(p.set_gpu_runtime(std::make_unique<ScriptedRuntime>(s))), 10, "runtime set");
            check(static_cast<bool>(p.initialize_with_profile(amd_apu(), config())), 11, "initialises");
            check(p.active_backend() == ActiveUpscaleBackend::Fsr4_1_2_Ml && p.telemetry().sdk_runtime_bound &&
                      p.telemetry().sdk_provider_version == "FSR 4.1.2" && p.compatibility().fsr_4_1_2_eligible,
                  12, "FSR 4 only because the runtime said so");
            check(!p.set_gpu_runtime(nullptr), 13, "runtime cannot change while initialised");
            const auto render = compute_render_resolution({1920, 1080}, QualityMode::Balanced);
            check(static_cast<bool>(p.dispatch(gpu_frame(render, {1920, 1080}))) && s.dispatches == 1 && cpu == 0 &&
                      s.last_reset, 14, "first GPU dispatch resets history; CPU hook not used");
            check(static_cast<bool>(p.dispatch(gpu_frame(render, {1920, 1080}))) && !s.last_reset, 15, "second keeps history");
            FrameDispatchParams missing = gpu_frame(render, {1920, 1080});
            missing.resources.motion_vectors = nullptr;
            const auto r = p.dispatch(missing);
            check(!r && r.error().code == LsrErrorCode::NullResource && s.dispatches == 2, 16, "missing motion vectors refused");
            FrameDispatchParams bad_cam = gpu_frame(render, {1920, 1080});
            bad_cam.camera_near = bad_cam.camera_far;
            check(!p.dispatch(bad_cam), 17, "degenerate camera refused");
            // Resize recreates the context at the new size, old one destroyed first.
            check(static_cast<bool>(p.resize_output({2560, 1440}, {2560, 1440})) && s.creates == 2 && s.live == 1 &&
                      s.last_output == Resolution2D{2560, 1440} && p.active_backend() == ActiveUpscaleBackend::Fsr4_1_2_Ml,
                  18, "resize recreates the context");
            p.shutdown();
            check(s.live == 0 && !p.initialized() && !p.telemetry().sdk_runtime_bound, 19, "shutdown destroys the context");
            check(static_cast<bool>(p.initialize_with_profile(amd_apu(), config())) && s.live == 1, 20, "re-initialise");
        }
        check(s.live == 0, 21, "provider destruction destroys the context");
    }

    // FSR 3.1.x: analytical, unless earlier FSR is disabled.
    {
        Script s{{"FSR 3.1.6"}};
        int cpu = 0;
        MtbLsrProProvider p(cpu_hook(cpu));
        (void)p.set_gpu_runtime(std::make_unique<ScriptedRuntime>(s));
        check(static_cast<bool>(p.initialize_with_profile(amd_apu(), config())) &&
                  p.active_backend() == ActiveUpscaleBackend::FsrEarlierAnalyticalFallback &&
                  p.telemetry().sdk_provider_version == "FSR 3.1.6" && !p.compatibility().fsr_4_1_2_eligible,
              30, "FSR 3.1.6 reported as analytical");
        auto cfg = config();
        cfg.enable_earlier_fsr_fallback = false;
        check(static_cast<bool>(p.initialize_with_profile(amd_apu(), cfg)) &&
                  p.active_backend() == ActiveUpscaleBackend::CpuUpscaleFallback && s.live == 0 &&
                  !p.telemetry().sdk_runtime_bound, 31, "earlier FSR disabled: CPU path, context released");
    }

    // Software adapter: the runtime is never asked.
    {
        Script s{{"FSR 4.1.2"}};
        int cpu = 0;
        MtbLsrProProvider p(cpu_hook(cpu));
        (void)p.set_gpu_runtime(std::make_unique<ScriptedRuntime>(s));
        auto soft = amd_apu();
        soft.is_software = true;
        check(static_cast<bool>(p.initialize_with_profile(soft, config())) && s.creates == 0 &&
                  p.active_backend() == ActiveUpscaleBackend::CpuUpscaleFallback, 40, "software adapter: CPU, not probed");
    }

    // Refused, unknown name, or throwing runtime: CPU fallback, nothing left live.
    for (int variant = 0; variant < 3; ++variant) {
        Script s{{variant == 0 ? std::string{} : std::string("FSR 9.0.0")}};
        s.throw_on_create = variant == 2;
        int cpu = 0;
        MtbLsrProProvider p(cpu_hook(cpu));
        (void)p.set_gpu_runtime(std::make_unique<ScriptedRuntime>(s));
        check(static_cast<bool>(p.initialize_with_profile(amd_apu(), config())) &&
                  p.active_backend() == ActiveUpscaleBackend::CpuUpscaleFallback && s.live == 0 &&
                  !p.telemetry().sdk_runtime_bound && p.telemetry().sdk_provider_version.empty(), 50 + variant,
              "runtime failure falls back to CPU");
        const auto render = compute_render_resolution({1920, 1080}, QualityMode::Balanced);
        FrameDispatchParams f{};
        f.render_resolution = render;
        f.output_resolution = {1920, 1080};
        check(static_cast<bool>(p.dispatch(f)) && cpu == 1 && s.dispatches == 0, 55 + variant, "CPU path dispatches");
    }

    // No CPU fallback and the runtime refuses: initialise fails cleanly.
    {
        Script s{{""}};
        MtbLsrProProvider p;   // no CPU hook
        (void)p.set_gpu_runtime(std::make_unique<ScriptedRuntime>(s));
        const auto r = p.initialize_with_profile(amd_apu(), config());
        check(!r && r.error().code == LsrErrorCode::SdkNotAvailable && !p.initialized() && s.live == 0, 60,
              "no backend at all: refused");
        Script ok{{"FSR 4.0.3"}};
        MtbLsrProProvider q;
        (void)q.set_gpu_runtime(std::make_unique<ScriptedRuntime>(ok));
        check(static_cast<bool>(q.initialize_with_profile(amd_apu(), config())) &&
                  q.active_backend() == ActiveUpscaleBackend::Fsr4_1_2_Ml, 61, "GPU runtime alone is enough");
        // Resize where the runtime then refuses, with no CPU path: provider shuts down.
        ok.names.push_back("");
        const auto rr = q.resize_output({1280, 720}, {1280, 720});
        check(!rr && !q.initialized() && ok.live == 0, 62, "failed recreate without CPU path shuts down");
    }
    // Resize where the runtime then refuses, with a CPU path: switches to CPU.
    {
        Script s{{"FSR 4.1.2", ""}};
        int cpu = 0;
        MtbLsrProProvider p(cpu_hook(cpu));
        (void)p.set_gpu_runtime(std::make_unique<ScriptedRuntime>(s));
        (void)p.initialize_with_profile(amd_apu(), config());
        check(static_cast<bool>(p.resize_output({1280, 720}, {1280, 720})) &&
                  p.active_backend() == ActiveUpscaleBackend::CpuUpscaleFallback && s.live == 0 &&
                  !p.telemetry().sdk_runtime_bound && p.telemetry().current_output_resolution == Resolution2D{1280, 720},
              63, "failed recreate with CPU path: CPU, said so");
    }
    // Moving a provider moves its runtime and live context.
    {
        Script s{{"FSR 4.1.2"}};
        int cpu = 0;
        MtbLsrProProvider a(cpu_hook(cpu));
        (void)a.set_gpu_runtime(std::make_unique<ScriptedRuntime>(s));
        (void)a.initialize_with_profile(amd_apu(), config());
        MtbLsrProProvider b(std::move(a));
        check(b.initialized() && b.has_gpu_runtime() && !a.has_gpu_runtime() && s.live == 1 &&
                  b.active_backend() == ActiveUpscaleBackend::Fsr4_1_2_Ml, 70, "move keeps the live context");
        b.shutdown();
        check(s.live == 0, 71, "moved-to provider destroys it");
    }

    // Session probe: reports the runtime's own answer; never on a software adapter.
    {
        graphics::AdapterFacts apu{};
        apu.description = L"AMD Radeon(TM) 890M Graphics";
        apu.vendor_id = graphics::kVendorAmd;
        apu.uma = true;
        apu.dxr_tier_1_0 = true;
        Script s{{"FSR 4.1.2 *"}};
        ScriptedRuntime rt(s);
        const auto probe = graphics::probe_fsr_runtime(&rt, apu, {1920, 1080});
        check(probe.attempted && probe.backend == ActiveUpscaleBackend::Fsr4_1_2_Ml &&
                  probe.provider_version == "FSR 4.1.2 *" && s.live == 0, 80, "probe: runtime's answer, context released");
        graphics::GraphicsQualitySession session;
        session.start(apu, {1920, 1080});
        session.set_fsr_probe(probe);
        const auto text = session.status_text();
        check(text.find(L"FSR runtime: FSR 4.1.2 * (ML), reported by the SDK") != std::wstring::npos &&
                  text.find(L"Upscaler: LSR CPU path") != std::wstring::npos, 81, "status keeps CPU active, names the runtime");

        Script s3{{"FSR 3.1.6"}};
        ScriptedRuntime rt3(s3);
        const auto p3 = graphics::probe_fsr_runtime(&rt3, apu, {1920, 1080});
        session.set_fsr_probe(p3);
        check(session.status_text().find(L"FSR 3.1.6 (analytical)") != std::wstring::npos, 82, "3.1.6 analytical");

        graphics::AdapterFacts basic = apu;   // CI runner display adapter: no software flag
        basic.vendor_id = graphics::kVendorMicrosoft;
        basic.is_software = false;
        Script sw{{"FSR 4.1.2"}};
        ScriptedRuntime rts(sw);
        const auto ps = graphics::probe_fsr_runtime(&rts, basic, {1920, 1080});
        check(!ps.attempted && sw.creates == 0 && ps.backend == ActiveUpscaleBackend::None, 83,
              "Microsoft adapter never probed");
        session.start(basic, {1280, 720});
        check(session.plan().config.raytracing.tier == RtTier::Disabled &&
                  session.status_text().find(L"(software)") != std::wstring::npos, 84,
              "vendor 0x1414 without the flag is still software: RT off");

        const auto none = graphics::probe_fsr_runtime(nullptr, apu, {1920, 1080}, "amd_fidelityfx_loader_dx12.dll was not found");
        session.start(apu, {1920, 1080});
        session.set_fsr_probe(none);
        check(!none.attempted && session.status_text().find(L"FSR runtime: amd_fidelityfx_loader_dx12.dll was not found") !=
                  std::wstring::npos, 85, "missing DLL reason shown");
        Script bad{{"FSR 7.0"}};
        ScriptedRuntime rtb(bad);
        const auto pb = graphics::probe_fsr_runtime(&rtb, apu, {1920, 1080});
        check(pb.attempted && pb.backend == ActiveUpscaleBackend::None && bad.live == 0 &&
                  pb.reason.find("unrecognised") != std::string::npos, 86, "unknown provider not reported as FSR");
        session.stop();
        check(session.fsr_probe().provider_version.empty(), 87, "stop clears the probe");
    }

    if (failures) { std::fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    std::puts("mtb_fsr_gpu_runtime_contract_test: all checks passed (CPU only; no GPU or SDK used)");
    return 0;
}
