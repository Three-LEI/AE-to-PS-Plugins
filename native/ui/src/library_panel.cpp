#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define _WIN32_WINNT 0x0A00
#include "psui/library_panel.hpp"
#include "psui/scrub_control.hpp"
#include "psui/color_sampling.hpp"
#include "psui/icons.hpp"
#include "psui/preview_status_shader.hpp"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include "psui/ui_metrics.hpp"
#include "psui/win_compat.hpp"
#include "psui/host_layers.hpp"
#include <algorithm>
#include <cmath>
#include <cfloat>
#include <cstdint>
#include <cstring>
#include <d3d11.h>
#include <dxgi.h>
#include <exception>
#include <filesystem>
#include <fstream>
#include <numbers>
#include <shellapi.h>
#include <vector>
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM,
                                                             LPARAM);
namespace psui {
namespace {
thread_local PanelTestHook *test_hook = nullptr;
bool rail_slider(double &value, double lo, double hi, float scale) {
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0);
  ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, 12 * scale);
  for (auto c :
       {ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive,
        ImGuiCol_SliderGrab, ImGuiCol_SliderGrabActive})
    ImGui::PushStyleColor(c, {0, 0, 0, 0});
  const bool changed = ImGui::SliderScalar(
      "##slider", ImGuiDataType_Double, &value, &lo, &hi, "",
      ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput);
  ImGui::PopStyleColor(5);
  ImGui::PopStyleVar(2);
  const auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
  const auto rail =
      rail_geometry(a.x, a.y, b.x - a.x, b.y - a.y, scale, value, lo, hi);
  const bool hot = ImGui::IsItemHovered() || ImGui::IsItemActive();
  auto *list = ImGui::GetWindowDrawList();
  list->AddLine({rail.left, rail.y}, {rail.right, rail.y},
                ImGui::GetColorU32(ImGuiCol_Border), rail.thickness);
  list->AddCircleFilled(
      {rail.center, rail.y}, rail.radius,
      ImGui::GetColorU32(hot ? ImGuiCol_ButtonHovered : ImGuiCol_Button), 24);
  list->AddCircle({rail.center, rail.y}, rail.radius,
                  ImGui::GetColorU32(ImGuiCol_Text), 24, std::max(1.f, scale));
  return changed;
}
bool open_source_repository(HWND owner) {
  if (test_hook && test_hook->open_url)
    return test_hook->open_url(source_repository);
  const std::string url(source_repository);
  const std::wstring wide(url.begin(), url.end());
  return reinterpret_cast<INT_PTR>(ShellExecuteW(owner, L"open", wide.c_str(),
                                                nullptr, nullptr, SW_SHOWNORMAL)) > 32;
}
void about_content(LibraryPanel &ui, const PluginInfo &info) {
  const auto content = about_text(info, ui.language(), false);
  ImGui::TextWrapped("%s", content.c_str());
  ui.mark("about.content");
  ImGui::Spacing();
  const auto blue = numeric_color(ImGui::GetStyle().Colors[ImGuiCol_WindowBg]);
  ImGui::PushStyleColor(ImGuiCol_Text, blue);
  ImGui::PushStyleColor(ImGuiCol_Button, {0, 0, 0, 0});
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, {0, 0, 0, 0});
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, {0, 0, 0, 0});
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0, 0});
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0);
  const auto label = ui.text(about_source) + "###about-source";
  const bool clicked = ImGui::Button(label.c_str());
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor(4);
  ui.mark("about.source");
  ui.items["about.source.color"] = blue;
  if (ImGui::IsItemHovered()) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    const auto a=ImGui::GetItemRectMin(), b=ImGui::GetItemRectMax();
    ImGui::GetWindowDrawList()->AddLine({a.x,b.y},{b.x,b.y},ImGui::GetColorU32(blue));
    ImGui::SetTooltip("%s", source_repository);
  }
  auto *storage=ImGui::GetStateStorage();
  const auto error=ImGui::GetID("about-source-error");
  if(clicked)storage->SetBool(error,!open_source_repository(ui.window()));
  if(storage->GetBool(error,false)){
    ImGui::TextWrapped("%s",ui.text("无法打开浏览器。 / Could not open the browser.").c_str());
    ui.mark("about.source.error");
    if(ui.button("about.source.copy","复制地址 / Copy URL"))ImGui::SetClipboardText(source_repository);
  }
}
void about_popup(LibraryPanel &ui, const PluginInfo &info) {
  const auto id = ui.text("关于 / About") + "###plugin-about";
  ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),
                          ImGuiCond_Appearing, {.5f, .5f});
  ImGui::SetNextWindowSize(
      {std::min(390 * ui.scale(),
                ImGui::GetIO().DisplaySize.x - 24 * ui.scale()),
       0},
      ImGuiCond_Always);
  bool open = true;
  if (ImGui::BeginPopupModal(id.c_str(), &open,
                             ImGuiWindowFlags_AlwaysAutoResize |
                                 ImGuiWindowFlags_NoSavedSettings)) {
    about_content(ui,info);
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    if (ui.button("about.close", "关闭 / Close", -1) ||
        ImGui::IsKeyPressed(ImGuiKey_Escape, false))
      ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
}
struct ThreadDpiScope {
  HANDLE previous =
      wincompat::set_thread_dpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  ThreadDpiScope() {
    if (!previous)
      previous =
          wincompat::set_thread_dpi(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE);
  }
  ~ThreadDpiScope() {
    if (previous)
      wincompat::set_thread_dpi(previous);
  }
};
template <class T> void release(T *&p) {
  if (p) {
    p->Release();
    p = nullptr;
  }
}
ImVec4 color(COLORREF c) {
  return {GetRValue(c) / 255.f, GetGValue(c) / 255.f, GetBValue(c) / 255.f, 1};
}
ImVec4 mix_color(const ImVec4 &from, const ImVec4 &to, float amount) {
  return {std::lerp(from.x, to.x, amount), std::lerp(from.y, to.y, amount),
          std::lerp(from.z, to.z, amount), 1};
}
void style(const Palette &c) {
  auto &s = ImGui::GetStyle();
  auto *p = s.Colors;
  p[ImGuiCol_WindowBg] = p[ImGuiCol_ChildBg] = color(c.bg);
  p[ImGuiCol_PopupBg] = color(c.field);
  p[ImGuiCol_TitleBg] = p[ImGuiCol_TitleBgActive] =
      p[ImGuiCol_TitleBgCollapsed] = color(c.button);
  p[ImGuiCol_Text] = color(c.text);
  p[ImGuiCol_TextDisabled] = color(c.border);
  p[ImGuiCol_Border] = color(c.border);
  p[ImGuiCol_FrameBg] = color(c.field);
  p[ImGuiCol_FrameBgHovered] = color(c.button);
  p[ImGuiCol_FrameBgActive] = color(c.pressed);
  p[ImGuiCol_Button] = color(c.button);
  p[ImGuiCol_ButtonHovered] = color(c.pressed);
  p[ImGuiCol_ButtonActive] = color(c.field);
  p[ImGuiCol_Header] = color(c.bg);
  p[ImGuiCol_HeaderHovered] = color(c.button);
  p[ImGuiCol_HeaderActive] = color(c.pressed);
  p[ImGuiCol_CheckMark] = p[ImGuiCol_SliderGrab] = color(c.text);
  p[ImGuiCol_SliderGrabActive] = color(c.border);
  p[ImGuiCol_ScrollbarBg] = color(c.bg);
  p[ImGuiCol_ScrollbarGrab] = color(c.border);
  p[ImGuiCol_ScrollbarGrabHovered] = p[ImGuiCol_ScrollbarGrabActive] =
      color(c.text);
  p[ImGuiCol_Separator] = color(c.track);
}
} // namespace
struct LibraryPanel::Impl {
  HWND window = nullptr;
  HWND preference_window = nullptr;
  LanguageMode language_mode = LanguageMode::follow_host;
  std::string locale;
  bool running = true, accept = false;
  bool numeric_escape = false;
  bool show_adjustments = true, has_adjustments = false;
  struct AdjustmentDrag {
    ImGuiID id = 0;
    bool owns_press = false;
    ImVec2 mouse{}, center{}, marker_offset{};
    double value = 0, y = 0, zoom = 1, angle = 0, rotation = 0;
  } adjustment_drag;
  int frames = 0;
  std::uintptr_t parameter_base = 0;
  std::vector<unsigned char> parameter_values;
  std::map<std::string, std::vector<unsigned char>> parameter_overrides;
  float dpi = 1, pending_dpi = 0;
  int min_width = 600, min_height = 400;
  float font_size = 0;
  int font_builds = 0;
  ImGuiStyle base_style;
  ImVector<ImWchar> glyphs;
  std::string font_path;
  UINT resize_w = 0, resize_h = 0;
  ID3D11Device *device = nullptr;
  ID3D11DeviceContext *context = nullptr;
  IDXGISwapChain *swap = nullptr;
  ID3D11RenderTargetView *target = nullptr;
  ID3D11Texture2D *texture = nullptr;
  ID3D11ShaderResourceView *view = nullptr;
  struct PreviewBitmap {
    HBITMAP bitmap = nullptr;
    const std::uint8_t *pixels = nullptr;
    int width = 0, height = 0;
    ~PreviewBitmap() { if (bitmap) DeleteObject(bitmap); }
    bool resize(int w, int h) {
      if (bitmap && width == w && height == h) return true;
      BITMAPINFO info{};
      info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
      info.bmiHeader.biWidth = w;
      info.bmiHeader.biHeight = -h;
      info.bmiHeader.biPlanes = 1;
      info.bmiHeader.biBitCount = 32;
      void *bits = nullptr;
      const auto next = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
      if (!next) return false;
      if (bitmap) DeleteObject(bitmap);
      bitmap = next;
      pixels = static_cast<const std::uint8_t *>(bits);
      width = w;
      height = h;
      return true;
    }
  } preview_bitmap;
  PreviewBitmap original_bitmap;
  ID3D11Texture2D *original_texture = nullptr;
  ID3D11ShaderResourceView *original_view = nullptr;
  int original_w = 0, original_h = 0;
  int compare_mode = 0;
  float compare_split = .5f;
  bool compare_drag = false;
  std::vector<std::uint8_t> compare_pixels;
  struct CachedImage {ID3D11ShaderResourceView* view=nullptr;int width=0,height=0;};
  std::map<std::string,CachedImage> cached_images;
  ID3D11BlendState *status_blend = nullptr;
  ID3D11PixelShader *status_shader = nullptr;
  bool status_resources_tried = false;
  int image_w = 0, image_h = 0;
  PreviewView displayed_preview;
  PreviewColorSampler color_sampler;
  struct {
    ImGuiID active=0, ready=0;
    double rgb[3]{};
    POINT click{};
    POINT start{};
    HCURSOR cursor=nullptr;
    bool clicked=false, cancel=false, error=false, initial_press=false;
    bool ignore_capture_loss=false;
  } color_pick;
  struct WheelEvent {float x,y,delta;};
  std::vector<WheelEvent> preview_wheels;
  RECT preview_rect{};
  bool render_target() {
    ID3D11Texture2D *buffer = nullptr;
    if (FAILED(swap->GetBuffer(0, __uuidof(ID3D11Texture2D),
                               reinterpret_cast<void **>(&buffer))))
      return false;
    const auto hr = device->CreateRenderTargetView(buffer, nullptr, &target);
    buffer->Release();
    return SUCCEEDED(hr);
  }
  bool create(bool software) {
    DXGI_SWAP_CHAIN_DESC d{};
    d.BufferCount = 2;
    d.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d.OutputWindow = window;
    d.SampleDesc.Count = 1;
    d.Windowed = TRUE;
    d.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0,
                                        D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL level;
    auto hr = D3D11CreateDeviceAndSwapChain(
        nullptr, software ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE,
        nullptr, 0, levels, 2, D3D11_SDK_VERSION, &d, &swap, &device, &level,
        &context);
    if (FAILED(hr) && !software) {
      release(swap);
      release(context);
      release(device);
      hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
                                         0, levels, 2, D3D11_SDK_VERSION, &d,
                                         &swap, &device, &level, &context);
    }
    return SUCCEEDED(hr) && render_target();
  }
  ~Impl() {
    for(auto& [key,image]:cached_images)release(image.view);
    release(status_shader);
    release(status_blend);
    release(original_view);
    release(original_texture);
    release(view);
    release(texture);
    release(target);
    if (context) {
      context->ClearState();
      context->Flush();
    }
    release(swap);
    release(context);
    release(device);
  }
};
namespace {
bool rebuild_scale(LibraryPanel::Impl &state, float scale,
                   const Palette &palette) {
  auto &io = ImGui::GetIO();
  // Re-rasterize at actual device pixels. Never magnify an old font atlas.
  ImGui_ImplDX11_InvalidateDeviceObjects();
  io.FontDefault = nullptr;
  io.Fonts->Clear();
  ImFontConfig cfg{};
  cfg.OversampleH = 2;
  cfg.OversampleV = 1;
  cfg.PixelSnapH = true;
  state.font_size = raster_font_pixels(scale);
  io.FontDefault = io.Fonts->AddFontFromFileTTF(
      state.font_path.c_str(), state.font_size, &cfg, state.glyphs.Data);
  io.FontGlobalScale = 1;
  io.FontAllowUserScaling = false;
  io.Fonts->Flags |= ImFontAtlasFlags_NoPowerOfTwoHeight;
  io.Fonts->TexDesiredWidth = scale <= 2.f ? 2048 : 4096;
  if (!io.FontDefault || !io.Fonts->Build() ||
      !ImGui_ImplDX11_CreateDeviceObjects())
    return false;
  ImGui::GetStyle() = state.base_style;
  ImGui::GetStyle().ScaleAllSizes(scale);
  style(palette);
  state.dpi = scale;
  ++state.font_builds;
  return true;
}
LRESULT CALLBACK proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  auto *p = reinterpret_cast<LibraryPanel::Impl *>(
      GetWindowLongPtrW(w, GWLP_USERDATA));
  if (msg == WM_NCCREATE) {
    p = static_cast<LibraryPanel::Impl *>(
        reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
    SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(p));
  }
  // Own mouse capture makes the disabled host canvas a read-only sample target.
  // Do not feed these clicks to ImGui or Photoshop's normal edit/tool handlers.
  if(p && p->color_pick.active) {
    if(msg==WM_SETCURSOR){SetCursor(p->color_pick.cursor);return TRUE;}
    if(msg==WM_LBUTTONDOWN || msg==WM_LBUTTONDBLCLK) {
      POINT point{static_cast<short>(LOWORD(lp)),static_cast<short>(HIWORD(lp))};
      ClientToScreen(w,&point);p->color_pick.click=point;p->color_pick.clicked=true;
      p->color_pick.initial_press=false;
      return 0;
    }
    if(msg==WM_LBUTTONUP && p->color_pick.initial_press) {
      p->color_pick.initial_press=false;
      POINT point{static_cast<short>(LOWORD(lp)),static_cast<short>(HIWORD(lp))};
      ClientToScreen(w,&point);
      if(std::hypot(double(point.x-p->color_pick.start.x),double(point.y-p->color_pick.start.y))>=3*p->dpi) {
        p->color_pick.click=point;p->color_pick.clicked=true;
      }
      // Finish ImGui's initiating button gesture, while retaining capture for a
      // click-to-arm or a drag-to-pick. The backend owns its mouse-button bits.
      p->color_pick.ignore_capture_loss=true;
      ImGui_ImplWin32_WndProcHandler(w,msg,wp,lp);
      SetCapture(w);
      p->color_pick.ignore_capture_loss=false;
      return 0;
    }
    if(msg==WM_RBUTTONDOWN || (msg==WM_KEYDOWN && wp==VK_ESCAPE)) {
      p->color_pick.cancel=true;return 0;
    }
    if(msg==WM_CAPTURECHANGED && reinterpret_cast<HWND>(lp)!=w && !p->color_pick.ignore_capture_loss)
      p->color_pick.cancel=true;
    if(msg==WM_KILLFOCUS)p->color_pick.cancel=true;
    if(msg==WM_LBUTTONUP || msg==WM_RBUTTONUP || msg==WM_MBUTTONDOWN ||
       msg==WM_MBUTTONUP || msg==WM_MOUSEWHEEL || msg==WM_MOUSEHWHEEL)
      return 0;
  }
  if(p && msg==WM_MOUSEWHEEL && ImGui::GetCurrentContext()) {
    POINT point{static_cast<short>(LOWORD(lp)),static_cast<short>(HIWORD(lp))};
    ScreenToClient(w,&point);
    if(PtInRect(&p->preview_rect,point) &&
       !ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopupId)) {
      if(p->preview_wheels.size()<64)
        p->preview_wheels.push_back({float(point.x),float(point.y),float(static_cast<short>(HIWORD(wp)))/WHEEL_DELTA});
      return 0;
    }
  }
  if (ImGui::GetCurrentContext() &&
      ImGui_ImplWin32_WndProcHandler(w, msg, wp, lp))
    return TRUE;
  switch (msg) {
  case WM_CLOSE:
    if (p)
      p->running = false;
    return 0;
  case WM_ERASEBKGND:
    return 1;
  case WM_PAINT:
    ValidateRect(w, nullptr);
    return 0;
  case WM_SIZE:
    if (p && wp != SIZE_MINIMIZED) {
      p->resize_w = LOWORD(lp);
      p->resize_h = HIWORD(lp);
    }
    return 0;
  case WM_GETMINMAXINFO: {
    // Windows can query tracking limits before WM_NCCREATE attaches Impl.
    // Applying the generic 400px minimum here would enlarge compact filters.
    if (!p)
      return DefWindowProcW(w, msg, wp, lp);
    auto *m = reinterpret_cast<MINMAXINFO *>(lp);
    const float s = p ? p->dpi : 1;
    MONITORINFO info{sizeof(info), {}, {}, 0};
    GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &info);
    RECT frame{0, 0, LONG((p ? p->min_width : 600) * s),
               LONG((p ? p->min_height : 400) * s)};
    wincompat::adjust_window_rect(&frame,
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME,
        FALSE, WS_EX_DLGMODALFRAME, UINT(std::round(96 * s)));
    m->ptMinTrackSize = {std::min(frame.right - frame.left,
                                  info.rcWork.right - info.rcWork.left),
                         std::min(frame.bottom - frame.top,
                                  info.rcWork.bottom - info.rcWork.top)};
    return 0;
  }
  case WM_SYSCOMMAND:
    if ((wp & 0xfff0) == SC_KEYMENU)
      return 0;
    break;
  case WM_DPICHANGED: {
    if (p)
      p->pending_dpi = HIWORD(wp) / 96.f;
    auto *r = reinterpret_cast<RECT *>(lp);
    SetWindowPos(w, nullptr, r->left, r->top, r->right - r->left,
                 r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
    return 0;
  }
  case WM_NCDESTROY:
    SetWindowLongPtrW(w, GWLP_USERDATA, 0);
    break;
  }
  return DefWindowProcW(w, msg, wp, lp);
}
} // namespace
HWND LibraryPanel::window() const { return impl->window; }
float LibraryPanel::scale() const { return impl->dpi; }
int LibraryPanel::frame() const { return impl->frames; }
float LibraryPanel::font_pixels() const { return impl->font_size; }
int LibraryPanel::font_generation() const { return impl->font_builds; }
Language LibraryPanel::language() const {
  return resolve_language(impl->language_mode, impl->locale);
}
LanguageMode LibraryPanel::language_mode() const { return impl->language_mode; }
std::string LibraryPanel::text(const char *bilingual) const {
  return std::string(localized_text(bilingual, language()));
}
void LibraryPanel::test_scale(float value) {
  if (!test_hook || !std::isfinite(value) || value < .75f || value > 4.f)
    return;
  RECT r;
  GetWindowRect(window(), &r);
  const float factor = value / scale();
  impl->pending_dpi = value;
  SetWindowPos(window(), nullptr, 0, 0,
               static_cast<int>(std::lround((r.right - r.left) * factor)),
               static_cast<int>(std::lround((r.bottom - r.top) * factor)),
               SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}
void LibraryPanel::close(bool accept) {
  impl->accept = accept;
  impl->running = false;
}
bool LibraryPanel::picking_color() const {return impl->color_pick.active!=0;}
bool LibraryPanel::color_swatch(const char *key, FilterRecord *host,
                               double rgb[3], ImVec2 size) {
  ImGui::PushID(key);
  const auto id=ImGui::GetID("##pick-target");
  bool changed=false;
  if(impl->color_pick.ready==id) {
    for(int k=0;k<3;++k)rgb[k]=impl->color_pick.rgb[k];
    impl->color_pick.ready=0;changed=true;
  }
  if(size.x<=0)size={54*scale(),20*scale()};
  if(ImGui::ColorButton("##color",{float(rgb[0]),float(rgb[1]),float(rgb[2]),1},
      ImGuiColorEditFlags_NoTooltip|ImGuiColorEditFlags_NoDragDrop,size))
    changed|=host_pick_rgb(host,rgb)==noErr;
  mark(key);
  if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
    ImGui::SetTooltip("%s",text("打开 PS 拾色器。 / Open Photoshop's color picker.").c_str());
  ImGui::SameLine();
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,0);
  for(auto c:{ImGuiCol_Button,ImGuiCol_ButtonHovered,ImGuiCol_ButtonActive})
    ImGui::PushStyleColor(c,{0,0,0,0});
  const bool pressed=ImGui::Button("##eyedropper",{28*scale(),std::max(22*scale(),size.y)});
  const bool activated=ImGui::IsItemActivated();
  const bool highlighted=ImGui::IsItemHovered()||ImGui::IsItemActive();
  ImGui::PopStyleColor(3);
  ImGui::PopStyleVar();
  const auto a=ImGui::GetItemRectMin(),b=ImGui::GetItemRectMax();
  draw_eyedropper_icon(ImGui::GetWindowDrawList(),{(a.x+b.x)*.5f,(a.y+b.y)*.5f},
                       20*scale(),highlighted?
                         ImGui::GetColorU32(numeric_color(ImGui::GetStyle().Colors[ImGuiCol_WindowBg])):
                         ImGui::GetColorU32(ImGuiCol_Text));
  if(pressed||activated) {
    impl->color_pick.active=id;impl->color_pick.ready=0;
    impl->color_pick.clicked=impl->color_pick.cancel=impl->color_pick.error=false;
    impl->color_pick.initial_press=ImGui::IsMouseDown(0);
    const auto mouse=ImGui::GetIO().MousePos;
    impl->color_pick.start={LONG(mouse.x),LONG(mouse.y)};ClientToScreen(window(),&impl->color_pick.start);
    impl->color_pick.cursor=host_eyedropper_cursor(host);
    SetCapture(window());
  }
  mark((std::string(key)+".pick").c_str());
  if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
    ImGui::SetTooltip("%s",text("吸管：点击后取色，或按住拖到目标后松开。支持缩览图、PS 画布和全屏幕；Esc 或右键取消。 / Eyedropper: click then pick, or drag and release. Preview, Photoshop canvas and full screen; Esc or right-click cancels.").c_str());
  ImGui::PopID();return changed;
}
void LibraryPanel::mark(const char *key) {
  auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
  items[key] = {a.x, a.y, b.x, b.y};
}
float LibraryPanel::button_height() const {
  return std::max(ImGui::GetFrameHeight(), 26.f * scale());
}
bool LibraryPanel::button(const char *key, const char *label, float width) {
  ImGui::PushID(key);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10 * scale());
  const bool result =
      ImGui::Button((text(label) + "###button").c_str(), {width, button_height()});
  mark(key);
  ImGui::PopStyleVar();
  ImGui::PopID();
  return result;
}
void LibraryPanel::parameter_defaults(const void *current, const void *defaults, size_t bytes) {
  impl->parameter_base = reinterpret_cast<std::uintptr_t>(current);
  const auto *first = static_cast<const unsigned char *>(defaults);
  impl->parameter_values.assign(first, first + bytes);
  impl->parameter_overrides.clear();
}
bool LibraryPanel::parameter_default(const void *field, void *out, size_t bytes) const {
  const auto address = reinterpret_cast<std::uintptr_t>(field);
  if(address < impl->parameter_base) return false;
  const auto offset = address - impl->parameter_base;
  if(offset > impl->parameter_values.size() || bytes > impl->parameter_values.size() - offset) return false;
  std::memcpy(out, impl->parameter_values.data() + offset, bytes);
  return true;
}
void LibraryPanel::number_default(const char *label, double value) {
  auto &bytes = impl->parameter_overrides[label]; bytes.resize(sizeof(value));
  std::memcpy(bytes.data(), &value, sizeof(value));
}
void LibraryPanel::choice_default(const char *label, int value) {
  auto &bytes = impl->parameter_overrides[label]; bytes.resize(sizeof(value));
  std::memcpy(bytes.data(), &value, sizeof(value));
}
namespace {
ImVec4 section_background() {
  const auto *colors = ImGui::GetStyle().Colors;
  return mix_color(colors[ImGuiCol_ChildBg], colors[ImGuiCol_Button], .65f);
}

void draw_parameter_label(LibraryPanel &ui, const char *label) {
  ImGui::AlignTextToFramePadding();
  ImGui::PushTextWrapPos(0);
  ImGui::TextUnformatted(ui.text(label).c_str());
  ImGui::PopTextWrapPos();
}

bool parameter_reset_icon(LibraryPanel &ui, const char *label) {
  ImGui::PushID(label);
  const float s=ui.scale(), h=ImGui::GetFrameHeight();
  const bool pressed=ImGui::InvisibleButton("##parameter-reset", {18*s,h});
  ui.mark((std::string(label)+".reset").c_str());
  const auto a=ImGui::GetItemRectMin();
  const ImVec2 center{a.x+9*s,a.y+h*.5f};
  auto *draw=ImGui::GetWindowDrawList();
  const auto *colors = ImGui::GetStyle().Colors;
  const auto blue = numeric_color(colors[ImGuiCol_WindowBg]);
  const bool hot = ImGui::IsItemHovered() || ImGui::IsItemActive();
  const auto ink = hot ? blue : mix_color(colors[ImGuiCol_ChildBg], blue, .71f);
  draw_reset_icon(draw, center, 16*s, ImGui::GetColorU32(ink));
  if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
    ImGui::SetTooltip("%s",ui.text("重置此参数 / Reset this parameter").c_str());
  ImGui::PopID();ImGui::SameLine(0,3*s);
  return pressed;
}
}
bool LibraryPanel::parameter_label(const char *label, void *value, size_t bytes) {
  std::vector<unsigned char> defaults(bytes);
  bool found=parameter_default(value,defaults.data(),bytes), changed=false;
  if(!found) {
    const auto it=impl->parameter_overrides.find(label);
    if(it!=impl->parameter_overrides.end() && it->second.size()==bytes) {defaults=it->second;found=true;}
  }
  if(found && parameter_reset_icon(*this,label) && std::memcmp(value,defaults.data(),bytes)!=0) {
    std::memcpy(value,defaults.data(),bytes);changed=true;
  }
  draw_parameter_label(*this, label);
  return changed;
}
bool LibraryPanel::point_label(const char *label, double &x, double &y) {
  double dx{},dy{};bool changed=false;
  if(parameter_default(&x,&dx,sizeof(dx)) && parameter_default(&y,&dy,sizeof(dy)) &&
     parameter_reset_icon(*this,label) && (x!=dx || y!=dy)) {x=dx;y=dy;changed=true;}
  draw_parameter_label(*this, label);
  return changed;
}
bool LibraryPanel::check(const char *label, bool &value) {
  ImGui::PushID(label);
  const bool changed =
      ImGui::Checkbox((text(label) + "###check").c_str(), &value);
  mark(label);
  ImGui::PopID();
  if (std::strcmp(label, "预览 / Preview") == 0) {
    ImGui::SameLine();
    preview_comparison();
  }
  return changed;
}
void LibraryPanel::preview_comparison() {
  if (!impl->view || impl->image_w <= 0 || impl->image_h <= 0) return;
  const float available = ImGui::GetContentRegionAvail().x;
  if (available < 90 * scale()) return;
  const char *choices[] = {
      "复合视图 / Composite", "显示原图 / Original",
      "滑动对比（垂直） / Split vertical",
      "滑动对比（水平） / Split horizontal"};
  const char *short_choices[] = {
      "复合 / Composite", "原图 / Original",
      "滑动·垂直 / Split V", "滑动·水平 / Split H"};
  const int safe_mode = std::clamp(impl->compare_mode, 0, 3);
  const auto compare_label = text("对比 / Compare") + ": " +
                             text(short_choices[safe_mode]);
  ImGui::PushID("preview-comparison");
  ImGui::SetNextItemWidth(std::min(178 * scale(), available));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4 * scale());
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {6 * scale(), 3 * scale()});
  if (ImGui::BeginCombo("##compare", compare_label.c_str(),
                        ImGuiComboFlags_HeightSmall)) {
    for (int i = 0; i < 4; ++i) {
      ImGui::PushID(i);
      if (ImGui::Selectable((text(choices[i]) + "###compare-item").c_str(),
                            safe_mode == i))
        impl->compare_mode = i;
      ImGui::PopID();
    }
    ImGui::EndCombo();
  }
  const auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
  items["preview.compare"] = {a.x, a.y, b.x, b.y};
  items["preview.compare.mode"] = {float(impl->compare_mode), 0, 0, 0};
  items["preview.compare.split"] = {impl->compare_split, 0, 0, 0};
  ImGui::PopStyleVar(2);
  ImGui::PopID();
}
bool LibraryPanel::section(const char *label, bool open) {
  const float s = scale();
  ImGui::Spacing();
  ImGui::PushID(label);
  ImGui::PushStyleColor(ImGuiCol_Header, section_background());
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {6*s, 5*s});
  const bool result =
      ImGui::CollapsingHeader((text(label) + "###section").c_str(),
                              open ? ImGuiTreeNodeFlags_DefaultOpen : 0);
  mark(label);
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor();
  ImGui::PopID();
  return result;
}
bool LibraryPanel::section_check(const char *label, bool &value) {
  const float s = scale();
  ImGui::Spacing();
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {6*s, 5*s});
  const auto start = ImGui::GetCursorScreenPos();
  const auto available = ImGui::GetContentRegionAvail();
  ImGui::GetWindowDrawList()->AddRectFilled(
      {start.x - 5*s, start.y},
      {start.x + available.x + 5*s, start.y + ImGui::GetFrameHeight()},
      ImGui::GetColorU32(section_background()), ImGui::GetStyle().FrameRounding);
  ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 3*s);
  const bool changed = check(label, value);
  ImGui::PopStyleVar();
  return changed;
}
bool LibraryPanel::numeric_value(const char *id, double &value, double minimum,
                                 double maximum, double units_per_pixel,
                                 bool integer, const char *format) {
  const auto result = scrub_number(id, value, minimum, maximum, units_per_pixel,
                                    scale(), integer, format);
  impl->numeric_escape |= result.consumed_escape;
  if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
    ImGui::SetTooltip("%s", text("左右拖动；Shift 加快 10 倍；Ctrl 放慢 10 倍；点击输入。 / Drag horizontally; Shift: 10x faster; Ctrl: 10x finer; click to type.").c_str());
  return result.changed;
}
bool LibraryPanel::begin_parameter_row(const char *id, bool with_secondary) {
  const float width = ImGui::GetContentRegionAvail().x;
  if (!ImGui::BeginTable(id, with_secondary ? 3 : 2, ImGuiTableFlags_SizingFixedFit))
    return false;

  const float gap = ImGui::GetStyle().CellPadding.x;
  ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed,
                          std::max(1.f, std::floor(width * .43f) - gap));
  if (with_secondary) {
    const float number = std::max(1.f, std::min(86 * scale(), std::floor(width * .24f)));
    ImGui::TableSetupColumn("number", ImGuiTableColumnFlags_WidthFixed, number);
  }
  ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 1);
  return true;
}
bool LibraryPanel::number(const char *label, double &value, double minimum,
                          double maximum, double slide_min, double slide_max,
                          bool enabled, bool integer) {
  ImGui::PushID(label);
  ImGui::BeginDisabled(!enabled);
  bool changed = false;
  if (begin_parameter_row("row", true)) {
    ImGui::TableNextColumn();
    changed |= parameter_label(label,value);
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-1);
    const double speed = integer ? 1.0 : std::clamp(
        std::abs(slide_max - slide_min) / 200.0, .005, 1.0);
    changed |= numeric_value("##value", value, minimum, maximum, speed, integer);
    mark(label);
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-1);
    changed |= rail_slider(value, slide_min, slide_max, scale());
    mark((std::string(label) + ".slider").c_str());
    ImGui::EndTable();
  }
  if (changed) {
    if (!std::isfinite(value))
      value = minimum;
    value = std::clamp(value, minimum, maximum);
    if (integer)
      value = std::round(value);
  }
  ImGui::EndDisabled();
  ImGui::PopID();
  return changed;
}
bool LibraryPanel::choice(const char *label, int &value,
                          const char *const *labels, int count) {
  ImGui::PushID(label);
  bool changed = false;
  if (begin_parameter_row("row")) {
    ImGui::TableNextColumn();
    changed |= parameter_label(label,value);
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-1);
    const bool open = ImGui::BeginCombo(
        "##choice", text(labels[std::clamp(value, 0, count - 1)]).c_str());
    mark(label);
    if (open) {
      for (int i = 0; i < count; ++i) {
        ImGui::PushID(i);
        if (ImGui::Selectable((text(labels[i]) + "###item").c_str(),
                              value == i)) {
          value = i;
          changed = true;
        }
        mark((std::string(label) + "/item/" + std::to_string(i)).c_str());
        if (value == i)
          ImGui::SetItemDefaultFocus();
        ImGui::PopID();
      }
      ImGui::EndCombo();
    }
    ImGui::EndTable();
  }
  ImGui::PopID();
  return changed;
}
bool LibraryPanel::preview(FilterRecord *host, const std::uint8_t *rgb, int w,
                           int h, const std::uint8_t *original) {
  if (!rgb || w <= 0 || h <= 0)
    return false;
  auto upload = [&](const std::uint8_t *source, int width, int height,
                    Impl::PreviewBitmap &bitmap, ID3D11Texture2D *&texture,
                    ID3D11ShaderResourceView *&view_ref, int &image_width,
                    int &image_height) {
    const std::uint8_t *pixels = source;
    bool converted = false;
    if (host && host->displayPixels && bitmap.resize(width, height)) {
      if (const auto dc = CreateCompatibleDC(nullptr)) {
        const auto old = SelectObject(dc, bitmap.bitmap);
        if (old && old != HGDI_ERROR) {
          if (host_display_rgb(host, dc, {0, 0, width, height}, source, width,
                               height)) {
            GdiFlush();
            pixels = bitmap.pixels;
            converted = true;
          }
          SelectObject(dc, old);
        }
        DeleteDC(dc);
      }
    }
    if (width != image_width || height != image_height) {
      D3D11_TEXTURE2D_DESC d{};
      d.Width = width;
      d.Height = height;
      d.MipLevels = 1;
      d.ArraySize = 1;
      d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
      d.SampleDesc.Count = 1;
      d.Usage = D3D11_USAGE_DYNAMIC;
      d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
      d.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
      ID3D11Texture2D *next_texture = nullptr;
      ID3D11ShaderResourceView *next_view = nullptr;
      if (FAILED(impl->device->CreateTexture2D(&d, nullptr, &next_texture)))
        return false;
      if (FAILED(impl->device->CreateShaderResourceView(next_texture, nullptr,
                                                        &next_view))) {
        release(next_texture);
        return false;
      }
      release(texture);
      release(view_ref);
      texture = next_texture;
      view_ref = next_view;
      image_width = width;
      image_height = height;
    }
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(impl->context->Map(texture, 0, D3D11_MAP_WRITE_DISCARD, 0,
                                  &mapped)))
      return false;
    for (int y = 0; y < height; ++y) {
      auto *row = reinterpret_cast<std::uint32_t *>(
          static_cast<std::uint8_t *>(mapped.pData) +
          std::size_t(y) * mapped.RowPitch);
      if (converted) {
        const auto *line = pixels + std::size_t(y) * width * 4;
        for (int x = 0; x < width; ++x)
          row[x] = line[x * 4 + 2] | (line[x * 4 + 1] << 8) |
                   (line[x * 4] << 16) | 0xff000000U;
      } else {
        const auto *line = pixels + std::size_t(y) * width * 3;
        for (int x = 0; x < width; ++x)
          row[x] = line[x * 3] | (line[x * 3 + 1] << 8) |
                   (line[x * 3 + 2] << 16) | 0xff000000U;
      }
    }
    impl->context->Unmap(texture, 0);
    return true;
  };
  if (!upload(rgb, w, h, impl->preview_bitmap, impl->texture, impl->view,
              impl->image_w, impl->image_h))
    return false;
  impl->color_sampler.pixels(rgb, w, h);
  if (original) {
    if (!upload(original, w, h, impl->original_bitmap, impl->original_texture,
                impl->original_view, impl->original_w, impl->original_h))
      return false;
  } else {
    release(impl->original_view);
    release(impl->original_texture);
    impl->original_w = impl->original_h = 0;
  }
  return true;
}
std::vector<std::uint8_t> &LibraryPanel::comparison_buffer() {
  return impl->compare_pixels;
}
bool LibraryPanel::cached_image(const char* key,const std::uint8_t* rgba,int width,int height,ImVec2 minimum,ImVec2 maximum){
 if(!key||!rgba||width<=0||height<=0||width>2048||height>2048)return false;
 auto found=impl->cached_images.find(key);
 if(found==impl->cached_images.end()){
  if(impl->cached_images.size()>=64)return false;
  D3D11_TEXTURE2D_DESC desc{};desc.Width=UINT(width);desc.Height=UINT(height);desc.MipLevels=1;desc.ArraySize=1;desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_IMMUTABLE;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
  D3D11_SUBRESOURCE_DATA data{};data.pSysMem=rgba;data.SysMemPitch=UINT(width*4);ID3D11Texture2D* texture=nullptr;ID3D11ShaderResourceView* view=nullptr;
  if(FAILED(impl->device->CreateTexture2D(&desc,&data,&texture)))return false;
  const auto result=impl->device->CreateShaderResourceView(texture,nullptr,&view);release(texture);if(FAILED(result))return false;
  found=impl->cached_images.emplace(key,Impl::CachedImage{view,width,height}).first;
 }
 if(found->second.width!=width||found->second.height!=height)return false;
 items[std::string("cached-image/")+key]={float(width),float(height),1,1};
 ImGui::GetWindowDrawList()->AddImage(reinterpret_cast<ImTextureID>(found->second.view),minimum,maximum);return true;
}
void LibraryPanel::image(float width, float height) {
  impl->color_sampler.visible=false;
  if (!impl->view) {
    ImGui::Dummy({width, height});
    return;
  }
  const float s = std::min(width / impl->image_w, height / impl->image_h);
  ImGui::Image(reinterpret_cast<ImTextureID>(impl->view),
               {impl->image_w * s, impl->image_h * s});
  mark("image");
  const auto lo=ImGui::GetItemRectMin(),hi=ImGui::GetItemRectMax();
  impl->color_sampler.geometry(lo,hi,lo,hi);
}
namespace {

using AdjustmentKind = PreviewAdjustments::Kind;
using Adjustment = PreviewAdjustments::Control;

struct AdjustmentPlacement {
  ImVec2 marker{}, anchor{}, center{};
  bool visible = false;
};

struct AdjustmentLayout {
  ImVec2 lo, hi, middle;
  const PreviewView& view;
  float dpi;
  ImVec2 screen(double x, double y) const {
    const double z = view.percent * .01;
    return {float(middle.x + (x - view.center_x()) * z), float(middle.y + (y - view.center_y()) * z)};
  }

  bool contains(ImVec2 point) const {
    return point.x >= lo.x && point.x <= hi.x && point.y >= lo.y && point.y <= hi.y;
  }

  ImVec2 inset(ImVec2 point) const {
    const float margin = 10 * dpi;
    const float x = std::min(margin, (hi.x - lo.x) * .5f), y = std::min(margin, (hi.y - lo.y) * .5f);
    return {std::clamp(point.x, lo.x + x, hi.x - x), std::clamp(point.y, lo.y + y, hi.y - y)};
  }

  AdjustmentPlacement place(const Adjustment& control) const {
    AdjustmentPlacement result;
    if (control.kind == AdjustmentKind::Point) {
      result.marker = screen(control.point_space.x(*control.value), control.point_space.y(*control.y));
    } else {
      result.center = screen(control.x_center, control.y_center);
      const double radians = std::remainder(control.phase + *control.value * control.units, 360.) * std::numbers::pi / 180;
      const float length = 35 * dpi;
      result.marker = {result.center.x + length * float(std::cos(radians)), result.center.y + length * float(std::sin(radians))};
    }
    result.anchor = result.marker;
    set_marker(result, result.anchor);
    return result;
  }

  void set_marker(AdjustmentPlacement& result, ImVec2 marker) const {
    result.visible = contains(marker);
    result.marker = inset(marker);
  }
};

float distance_squared(ImVec2 a, ImVec2 b) {
  const float dx = a.x - b.x, dy = a.y - b.y;
  return dx * dx + dy * dy;
}

auto place_adjustments(const AdjustmentLayout& layout, std::span<const Adjustment> controls,
                       const LibraryPanel::Impl::AdjustmentDrag& drag) {
  std::array<AdjustmentPlacement, PreviewAdjustments::max_controls> placed{};
  constexpr ImVec2 offsets[] = {{0, 0}, {1, 0}, {0, -1}, {-1, 0}, {0, 1}, {1, -1}, {-1, -1}, {-1, 1}, {1, 1}};
  const float spacing = 21 * layout.dpi;
  for (std::size_t i = 0; i < controls.size(); ++i) {
    const auto& control = controls[i];
    auto& placement = placed[i];
    placement = layout.place(control);
    if (!placement.visible) continue;
    if (drag.id == ImGui::GetID(control.label)) {
      layout.set_marker(placement, {placement.anchor.x + drag.marker_offset.x, placement.anchor.y + drag.marker_offset.y});
      continue;
    }
    // Separate coincident controls while keeping their original document coordinates.
    for (const auto& offset : offsets) {
      const ImVec2 target{placement.anchor.x + offset.x * spacing, placement.anchor.y + offset.y * spacing};
      if (!layout.contains(target)) continue;
      const auto candidate = layout.inset(target);
      bool overlaps = false;
      for (std::size_t j = 0; j < i; ++j) {
        if (placed[j].visible && distance_squared(candidate, placed[j].marker) < spacing * spacing * .95f) {
          overlaps = true;
          break;
        }
      }
      if (!overlaps) {
        layout.set_marker(placement, candidate);
        break;
      }
    }
  }
  return placed;
}

double pointer_angle(ImVec2 mouse, ImVec2 center) {
  return std::atan2(double(mouse.y - center.y), double(mouse.x - center.x)) * 180 / std::numbers::pi;
}

bool set_adjustment(const Adjustment& control, double value, double y) {
  if (!std::isfinite(value) || (control.y && !std::isfinite(y))) return false;
  value = std::clamp(value, control.minimum, control.maximum);
  bool changed = value != *control.value;
  *control.value = value;
  if (control.y) {
    y = std::clamp(y, control.minimum, control.maximum);
    changed |= y != *control.y;
    *control.y = y;
  }
  return changed;
}

bool drag_adjustment(const Adjustment& control, LibraryPanel::Impl::AdjustmentDrag& drag, ImVec2 mouse) {
  if (control.kind == AdjustmentKind::Point) {
    const double dx = mouse.x - drag.mouse.x, dy = mouse.y - drag.mouse.y;
    return set_adjustment(control, drag.value + dx / (drag.zoom * control.point_space.x_units),
                          drag.y + dy / (drag.zoom * control.point_space.y_units));
  }
  const ImVec2 pointer{mouse.x - drag.marker_offset.x, mouse.y - drag.marker_offset.y};
  if (distance_squared(pointer, drag.center) < 1) return false;
  const double angle = pointer_angle(pointer, drag.center);
  drag.rotation += std::remainder(angle - drag.angle, 360.);
  drag.angle = angle;
  double value = drag.value + drag.rotation / control.units;
  if (control.maximum - control.minimum >= 360) {
    if (value < control.minimum) value += 360 * std::ceil((control.minimum - value) / 360);
    if (value > control.maximum) value -= 360 * std::ceil((value - control.maximum) / 360);
  }
  return set_adjustment(control, value, 0);
}

constexpr ImU32 adjustment_ink = IM_COL32(255, 255, 255, 255);
constexpr ImU32 adjustment_outline = IM_COL32(12, 15, 19, 190);

void paint_adjustment_line(ImDrawList* list, ImVec2 from, ImVec2 to, float scale) {
  list->AddLine(from, to, adjustment_outline, 2.5f * scale);
  list->AddLine(from, to, adjustment_ink, scale);
}

void paint_adjustment(float s, const Adjustment& control,
                      const AdjustmentPlacement& placement, bool selected) {
  auto* list = ImGui::GetWindowDrawList();
  const auto marker = placement.marker;
  const auto anchor = placement.anchor;
  if (distance_squared(anchor, marker) > 0) paint_adjustment_line(list, anchor, marker, s);
  const float stroke = (selected ? 1.6f : 1.25f) * s;
  if (control.kind == AdjustmentKind::Point) {
    draw_position_icon(list, marker, 20 * s, selected, adjustment_outline, stroke + 1.5f * s);
    draw_position_icon(list, marker, 20 * s, selected, adjustment_ink, stroke);
  } else {
    paint_adjustment_line(list, placement.center, anchor, s);
    list->AddCircle(marker, 5 * s, adjustment_outline, 0, stroke + 1.5f * s);
    list->AddCircle(marker, 5 * s, adjustment_ink, 0, stroke);
  }
}

} // namespace

bool LibraryPanel::image_view(PreviewView &v, const ProxyImage &source, const PreviewAdjustments &adjustments) {
  impl->color_sampler.visible=false;
  const auto a = ImGui::GetCursorScreenPos();
  ImGui::InvisibleButton("##preview-pan", {v.width, v.height}, ImGuiButtonFlags_MouseButtonLeft);
  mark("image");
  // Keep the last complete image and transform together until a new ROI is ready.
  items["preview.source"]={float(source.origin_x),float(source.origin_y),float(source.origin_x+source.width*source.step),float(source.origin_y+source.height*source.step)};
  if (!v.dirty) impl->displayed_preview=v;
  const auto shown=impl->displayed_preview;
  const ImVec2 end{a.x+v.width,a.y+v.height};
  const ImVec2 mid{a.x+v.width*.5f,a.y+v.height*.5f};
  const bool image_ready = impl->view && source.width > 0 && source.height > 0;
  const bool original_ready = impl->original_view && impl->image_w > 0 &&
                              impl->original_w == impl->image_w &&
                              impl->original_h == impl->image_h;
  const bool split_vertical = impl->compare_mode == 2 && original_ready;
  const bool split_horizontal = impl->compare_mode == 3 && original_ready;
  const bool split = split_vertical || split_horizontal;
  const bool show_original = impl->compare_mode == 1 && original_ready;
  const auto controls = adjustments.controls();
  impl->has_adjustments = !controls.empty();
  const bool show = image_ready && impl->show_adjustments && impl->has_adjustments &&
                    impl->compare_mode == 0;
  const AdjustmentLayout layout{a, end, mid, shown, scale()};
  const ImVec2 mouse = ImGui::GetMousePos();
  auto& drag = impl->adjustment_drag;
  const bool hovered = ImGui::IsItemHovered(), active = ImGui::IsItemActive();
  const bool pressed = ImGui::IsMouseDown(ImGuiMouseButton_Left);
  const bool clicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  const bool released = ImGui::IsItemDeactivated() && ImGui::IsMouseReleased(ImGuiMouseButton_Left);
  if (!active && !released) drag = {};
  const float split_x = a.x + std::clamp(impl->compare_split, .02f, .98f) * v.width;
  const float split_y = a.y + std::clamp(impl->compare_split, .02f, .98f) * v.height;
  const bool split_near = split && image_ready && hovered && !picking_color() &&
      (split_vertical ? std::abs(mouse.x - split_x) <= 8 * scale()
                      : std::abs(mouse.y - split_y) <= 8 * scale());
  if (split_near && clicked) impl->compare_drag = true;
  if (impl->compare_drag && pressed) {
    impl->compare_split = std::clamp(
        split_vertical ? (mouse.x - a.x) / std::max(1.f, v.width)
                       : (mouse.y - a.y) / std::max(1.f, v.height),
        .02f, .98f);
  } else if (!pressed) {
    impl->compare_drag = false;
  }
  const bool split_active = split_near || impl->compare_drag;
  int hot = -1, held = -1;
  float distance = FLT_MAX;
  bool changed = false;
  std::array<AdjustmentPlacement, PreviewAdjustments::max_controls> placements{};
  if (show) {
    placements = place_adjustments(layout, controls, drag);
    for (int i = 0; i < int(controls.size()); ++i) {
      const auto& control = controls[i];
      const auto& placement = placements[i];
      if (drag.id == ImGui::GetID(control.label)) held = i;
      if (!placement.visible || !hovered || split_active || picking_color() || (pressed && !clicked)) continue;
      const float next = distance_squared(mouse, placement.marker);
      if (next > 100 * scale() * scale()) continue;
      if (next < distance) { hot = i; distance = next; }
    }
    if (hot >= 0 && active && clicked) {
      const auto& control = controls[hot];
      const auto& placement = placements[hot];
      const auto center = placement.center;
      drag = {};
      drag.id = ImGui::GetID(control.label);
      drag.owns_press = true;
      drag.mouse = mouse;
      drag.center = center;
      drag.value = *control.value;
      drag.y = control.y ? *control.y : 0;
      drag.zoom = shown.percent * .01;
      drag.marker_offset = {placement.marker.x - placement.anchor.x, placement.marker.y - placement.anchor.y};
      const ImVec2 pointer{mouse.x - drag.marker_offset.x, mouse.y - drag.marker_offset.y};
      drag.angle = pointer_angle(pointer, center);
      held = hot;
    }
    if (drag.owns_press && active) ImGui::SetItemKeyOwner(ImGuiKey_Escape);
    if (held >= 0 && !picking_color() && drag.zoom > 0) {
      const auto& control = controls[held];
      if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        changed = *control.value != drag.value || (control.y && *control.y != drag.y);
        *control.value = drag.value;
        if (control.y) *control.y = drag.y;
        drag.id = 0;
        held = -1;
        impl->numeric_escape = true;
      } else if (!clicked && ImGui::IsMousePosValid(&mouse) &&
                 (ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0) || released)) {
        changed = drag_adjustment(control, drag, mouse);
      }
    }
    if (changed) placements = place_adjustments(layout, controls, drag);
  }
  impl->preview_rect={LONG(std::floor(a.x)),LONG(std::floor(a.y)),LONG(std::ceil(a.x+v.width)),LONG(std::ceil(a.y+v.height))};
  // Native wheel messages carry the event's actual screen position. Do not
  // use a possibly delayed ImGui hover position to route Windows scrolling.
  for(const auto& event:impl->preview_wheels)
    if(!ImGui::IsMouseDown(0)&&event.x>=a.x&&event.x<a.x+v.width&&event.y>=a.y&&event.y<a.y+v.height)
      v.wheel(event.delta,event.x-a.x,event.y-a.y);
  impl->preview_wheels.clear();
  if(ImGui::IsItemHovered()) {
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
    const auto& io=ImGui::GetIO();
    if(test_hook&&!test_hook->native_wheel_input&&!ImGui::IsMouseDown(0)&&io.MouseWheel!=0)
      v.wheel(io.MouseWheel,io.MousePos.x-a.x,io.MousePos.y-a.y);
  }
  if ((hovered || active) && !drag.owns_press && hot < 0 && !picking_color() && !split_active) {
    if(v.limit_x()>0 || v.limit_y()>0) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    if(ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0))v.recenter();
    else if(ImGui::IsItemActive() && ImGui::IsMouseDragging(0)) {
      const auto delta=ImGui::GetIO().MouseDelta;v.pan(delta.x,delta.y);
    }
    if(ImGui::IsItemHovered() && !ImGui::IsMouseDown(0))
      ImGui::SetTooltip("%s",text("滚轮缩放；拖动平移；双击居中。 / Wheel to zoom; drag to pan; double-click to center.").c_str());
  }
  if (split_active) {
    ImGui::SetMouseCursor(split_vertical ? ImGuiMouseCursor_ResizeEW
                                         : ImGuiMouseCursor_ResizeNS);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
      ImGui::SetTooltip("%s", text("拖动对比线 / Drag the comparison line").c_str());
  }
  if (hot >= 0 || held >= 0) {
    const auto& control = controls[held >= 0 ? held : hot];
    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    const auto label = text(control.label);
    if (control.y) ImGui::SetTooltip("%s  %.4g, %.4g", label.c_str(), *control.value, *control.y);
    else ImGui::SetTooltip("%s  %.5g", label.c_str(), *control.value);
  }
  auto *list = ImGui::GetWindowDrawList();
  items["preview.transform"]={float(v.percent),float(v.pan_x),float(v.pan_y),v.fitted?1.f:0.f};
  list->AddRectFilled(a,end,ImGui::GetColorU32(ImGuiCol_FrameBg));
  const auto border=[&]{list->AddRect(a,{end.x-1,end.y-1},ImGui::GetColorU32(ImGuiCol_Border),0,0,std::max(1.f,scale()));};
  if (!image_ready) {border();return changed;}
  const double z = shown.percent / 100;
  const ImVec2 lo{float(mid.x + (source.origin_x - shown.center_x()) * z),
                  float(mid.y + (source.origin_y - shown.center_y()) * z)};
  const ImVec2 hi{float(lo.x + source.width * source.step * z),
                  float(lo.y + source.height * source.step * z)};
  const ImVec2 clip_lo{
      std::max(a.x, float(mid.x + (v.bounds.left - shown.center_x()) * z)),
      std::max(a.y, float(mid.y + (v.bounds.top - shown.center_y()) * z))};
  const ImVec2 clip_hi{
      std::min(a.x + v.width,
               float(mid.x + (v.bounds.right - shown.center_x()) * z)),
      std::min(a.y + v.height,
               float(mid.y + (v.bounds.bottom - shown.center_y()) * z))};
  list->PushClipRect(clip_lo, clip_hi, true);
  if (show_original) {
    list->AddImage(reinterpret_cast<ImTextureID>(impl->original_view), lo, hi);
  } else {
    list->AddImage(reinterpret_cast<ImTextureID>(impl->view), lo, hi);
    if (split) {
      ImVec2 original_hi = clip_hi;
      if (split_vertical)
        original_hi.x = std::min(original_hi.x, split_x);
      else
        original_hi.y = std::min(original_hi.y, split_y);
      if (original_hi.x > clip_lo.x && original_hi.y > clip_lo.y) {
        list->PushClipRect(clip_lo, original_hi, true);
        list->AddImage(reinterpret_cast<ImTextureID>(impl->original_view), lo, hi);
        list->PopClipRect();
      }
    }
  }
  list->PopClipRect();
  impl->color_sampler.geometry(lo,hi,clip_lo,clip_hi);
  border();
  if (split) {
    const ImVec2 line_start = split_vertical
        ? ImVec2(split_x, clip_lo.y) : ImVec2(clip_lo.x, split_y);
    const ImVec2 line_end = split_vertical
        ? ImVec2(split_x, clip_hi.y) : ImVec2(clip_hi.x, split_y);
    list->AddLine(line_start, line_end, IM_COL32(10, 12, 16, 190), 3 * scale());
    list->AddLine(line_start, line_end, IM_COL32(255, 255, 255, 235), scale());
    const ImVec2 handle{(line_start.x + line_end.x) * .5f,
                        (line_start.y + line_end.y) * .5f};
    list->AddCircleFilled(handle, 8 * scale(), IM_COL32(10, 12, 16, 210), 24);
    list->AddCircleFilled(handle, 6 * scale(), IM_COL32(245, 247, 250, 245), 24);
    list->AddCircle(handle, 6 * scale(), IM_COL32(10, 12, 16, 210), 24,
                    std::max(1.f, scale()));
  }
  if (test_hook) items["preview.adjustments"] = {float(controls.size()), show ? 1.f : 0.f, float(held), 0};
  if (show) {
    list->PushClipRect(a, end, true);
    if (const auto* guide = adjustments.guide()) {
      const auto p1 = layout.screen(guide->x1, guide->y1), p2 = layout.screen(guide->x2, guide->y2);
      paint_adjustment_line(list, p1, p2, scale());
    }
    for (int i = 0; i < int(controls.size()); ++i) {
      const auto& control = controls[i];
      const auto& placement = placements[i];
      if (!placement.visible) continue;
      paint_adjustment(scale(), control, placement, i == hot || i == held);
      if (test_hook) {
        const auto key = "preview.adjustment." + std::to_string(i);
        items[key] = {placement.marker.x, placement.marker.y, float(*control.value), control.y ? float(*control.y) : 0};
      }
    }
    list->PopClipRect();
  }
  return changed;
}
void LibraryPanel::begin_filter_preview(PreviewView &view, VRect bounds, float extra_height) {
  const float target = filter_preview_extent * scale();
  const auto& style = ImGui::GetStyle();
  const float width = std::clamp(ImGui::GetContentRegionAvail().x - style.ItemSpacing.x - 330 * scale(), 1.f, target);
  ImGui::BeginChild("preview-side", {width, 0}, ImGuiChildFlags_None,
                   ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  // Preview, adaptive quality, background, handles and zoom slider. Also
  // reserve the Fit row and room for optional preview messages.
  const float controls = 5 * ImGui::GetFrameHeightWithSpacing() + button_height() + style.ItemSpacing.y +
      2 * ImGui::GetTextLineHeightWithSpacing();
  const float height = std::clamp(ImGui::GetContentRegionAvail().y - controls - extra_height, 1.f, target);
  view.configure(bounds, width, height);
}

void LibraryPanel::begin_filter_parameters(ImGuiWindowFlags flags) {
  const float s = scale();
  const auto *colors = ImGui::GetStyle().Colors;
  ImGui::PushStyleColor(ImGuiCol_ChildBg,
      mix_color(colors[ImGuiCol_WindowBg], colors[ImGuiCol_FrameBg], .43f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {10*s, 10*s});
  ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6*s);
  ImGui::BeginChild("parameters", {0, 0}, ImGuiChildFlags_AlwaysUseWindowPadding, flags);
  ImGui::PopStyleVar(2);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4*s);
  ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, {5*s, 1*s});
}

void LibraryPanel::end_filter_parameters() {
  ImGui::PopStyleVar(2);
  ImGui::EndChild();
  ImGui::PopStyleColor();
}

float LibraryPanel::filter_footer_height() const {
  return 3 * (button_height() + ImGui::GetStyle().ItemSpacing.y);
}

bool LibraryPanel::preview_zoom(PreviewView &v) {
  ImGui::PushID("preview-zoom");
  if (impl->has_adjustments) {
    check("显示调整控件 / Show Adjustment Controls", impl->show_adjustments);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
      ImGui::SetTooltip("%s", text("左键拖动手柄调参，拖动空白处平移预览。 / Drag a handle with the left button. Drag empty space to pan.").c_str());
  }
  const float row_y=ImGui::GetCursorPosY();
  ImGui::SetCursorPosY(row_y+std::max(0.f,(button_height()-ImGui::GetFrameHeight())*.5f));
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(text("缩放 / Zoom").c_str());
  ImGui::SameLine();
  ImGui::SetNextItemWidth(70 * scale());
  double percent = v.percent;
  bool changed = numeric_value("##percent", percent,
      std::min(.01, v.fit_percent()), std::max(800.0, v.fit_percent()), 1, false,
      percent < 10 ? "%.2f%%" : "%.1f%%");
  mark("preview.zoom");
  if (changed)
    v.zoom(percent);
  ImGui::SameLine();
  ImGui::SetCursorPosY(row_y);
  if (button("preview.fit", "适合 / Fit", -1)) {
    v.fit();
    changed = true;
  }
  ImGui::SetNextItemWidth(-1);
  double position = std::log2(std::max(.000001, v.percent));
  if (rail_slider(position, std::log2(std::min(.01, v.fit_percent())),
                  std::log2(std::max(800.0, v.fit_percent())), scale())) {
    v.zoom(std::exp2(position));
    changed = true;
  }
  mark("preview.zoom.slider");
  if (ImGui::IsItemHovered())
    ImGui::SetTooltip(
        "%s", text("仅缩放预览；100% 为一个图像像素对应一个屏幕像素。 / View "
                   "only; 100% is one image pixel per screen pixel.")
                  .c_str());
  ImGui::PopID();
  return changed;
}
void LibraryPanel::preview_status(bool busy) {
  const auto image=items.find("image");
  if(!busy||image==items.end())return;
  if(!impl->status_resources_tried){
    impl->status_resources_tried=true;
    D3D11_BLEND_DESC desc{};auto& target=desc.RenderTarget[0];target.BlendEnable=TRUE;
    // With premultiplied white glyph coverage a: a*(1-d)+d*(1-a).
    // Thus full coverage is exactly the Difference result 1-d.
    target.SrcBlend=D3D11_BLEND_INV_DEST_COLOR;target.DestBlend=D3D11_BLEND_INV_SRC_COLOR;target.BlendOp=D3D11_BLEND_OP_ADD;
    target.SrcBlendAlpha=D3D11_BLEND_ONE;target.DestBlendAlpha=D3D11_BLEND_INV_SRC_ALPHA;target.BlendOpAlpha=D3D11_BLEND_OP_ADD;
    target.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
    if(FAILED(impl->device->CreateBlendState(&desc,&impl->status_blend))||
       FAILED(impl->device->CreatePixelShader(preview_status_shader,sizeof(preview_status_shader),nullptr,&impl->status_shader))){
      release(impl->status_blend);release(impl->status_shader);
    }
  }
  const auto r=image->second;const float pad=7*scale();
  const auto label=text("正在计算… / Rendering preview…");const auto extent=ImGui::CalcTextSize(label.c_str());
  const ImVec2 origin{std::floor(r.x+pad),std::floor(r.y+pad)};
  auto* list=ImGui::GetWindowDrawList();list->PushClipRect({r.x,r.y},{r.z,r.w},true);
  const bool difference=impl->status_blend&&impl->status_shader;
  // The outline shader emits only outside glyph coverage, leaving the actual
  // background under solid letters intact for Difference blending.
  if(difference){
    list->AddCallback([](const ImDrawList*,const ImDrawCmd* command){
      auto* state=static_cast<Impl*>(command->UserCallbackData);state->context->PSSetShader(state->status_shader,nullptr,0);
    },impl);
    list->AddText(origin,IM_COL32(0,0,0,210),label.c_str());
  }else{
    const float edge=std::max(1.f,scale());
    for(auto offset:std::array<ImVec2,4>{{{-edge,0},{edge,0},{0,-edge},{0,edge}}})
      list->AddText({origin.x+offset.x,origin.y+offset.y},IM_COL32(0,0,0,210),label.c_str());
  }
  if(difference)list->AddCallback([](const ImDrawList*,const ImDrawCmd* command){
    auto* state=static_cast<Impl*>(command->UserCallbackData);
    const float factors[4]={0,0,0,0};state->context->OMSetBlendState(state->status_blend,factors,0xffffffff);
    state->context->PSSetShader(state->status_shader,nullptr,0);
  },impl);
  list->AddText(origin,IM_COL32_WHITE,label.c_str());
  if(difference)list->AddCallback(ImDrawCallback_ResetRenderState,nullptr);
  list->PopClipRect();
  items["preview.status"]={origin.x,origin.y,std::min(r.z,origin.x+extent.x),std::min(r.w,origin.y+extent.y)};
  items["preview.status.mode"]={difference?1.f:0.f,0,0,0};
}
bool LibraryPanel::capture(const wchar_t *path) {
  ID3D11Texture2D *back = nullptr;
  if (FAILED(impl->swap->GetBuffer(0, __uuidof(ID3D11Texture2D),
                                   reinterpret_cast<void **>(&back))))
    return false;
  D3D11_TEXTURE2D_DESC d;
  back->GetDesc(&d);
  d.Usage = D3D11_USAGE_STAGING;
  d.BindFlags = 0;
  d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
  ID3D11Texture2D *staging = nullptr;
  if (FAILED(impl->device->CreateTexture2D(&d, nullptr, &staging))) {
    release(back);
    return false;
  }
  impl->context->CopyResource(staging, back);
  release(back);
  D3D11_MAPPED_SUBRESOURCE map{};
  if (FAILED(impl->context->Map(staging, 0, D3D11_MAP_READ, 0, &map))) {
    release(staging);
    return false;
  }
  BITMAPFILEHEADER fh{};
  BITMAPINFOHEADER bi{};
  bi.biSize = sizeof(bi);
  bi.biWidth = d.Width;
  bi.biHeight = -static_cast<LONG>(d.Height);
  bi.biPlanes = 1;
  bi.biBitCount = 32;
  fh.bfType = 0x4d42;
  fh.bfOffBits = sizeof(fh) + sizeof(bi);
  fh.bfSize = fh.bfOffBits + d.Width * d.Height * 4;
  std::ofstream file(std::filesystem::path(path), std::ios::binary);
  file.write(reinterpret_cast<const char *>(&fh), sizeof(fh));
  file.write(reinterpret_cast<const char *>(&bi), sizeof(bi));
  std::vector<std::uint32_t> row(d.Width);
  for (UINT y = 0; y < d.Height; ++y) {
    auto *source =
        static_cast<const std::uint8_t *>(map.pData) + map.RowPitch * y;
    for (UINT x = 0; x < d.Width; ++x)
      row[x] =
          (source[x * 4] << 16) | (source[x * 4 + 1] << 8) | source[x * 4 + 2];
    file.write(reinterpret_cast<const char *>(row.data()), row.size() * 4);
  }
  impl->context->Unmap(staging, 0);
  release(staging);
  return file.good();
}
void set_panel_test_hook(PanelTestHook *hook) { test_hook = hook; }
void show_host_about(const PluginInfo &info, const wchar_t *title) {
  HMODULE module=nullptr;
  GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                    reinterpret_cast<LPCWSTR>(&show_host_about),&module);
  run_library_panel(module,GetActiveWindow(),nullptr,title,440,320,
    [&](LibraryPanel& ui){
      about_content(ui,info);
      ImGui::Spacing();ImGui::Separator();ImGui::Spacing();
      if(ui.button("about.close","关闭 / Close",-1))ui.close(false);
    },info.name);
}
INT_PTR run_library_panel(HINSTANCE module, HWND owner, FilterRecord *host,
                          const wchar_t *title, int width, int height,
                          const std::function<void(LibraryPanel &)> &draw,
                          const char *localized_text, const PluginInfo *info) {
  wincompat::ScopedLegacyDpi legacy_dpi(test_hook && test_hook->force_legacy_dpi);
  ThreadDpiScope dpi_scope;
  const wchar_t *cls = L"ZaYu.LibraryPanel.ImGui.1";
  LibraryPanel::Impl state;
  state.min_width = std::min(width, 600);
  state.min_height = std::min(height, 400);
  state.locale = test_hook ? test_hook->host_locale : host_locale(host);
  constexpr auto language_property = L"ZaYu.AEPS.UILanguage.v1";
  if (!test_hook && owner) {
    state.preference_window = GetAncestor(owner, GA_ROOTOWNER);
    DWORD process_id = 0;
    GetWindowThreadProcessId(state.preference_window, &process_id);
    if (process_id != GetCurrentProcessId())
      state.preference_window = nullptr;
    const auto saved = reinterpret_cast<UINT_PTR>(
        GetPropW(state.preference_window, language_property));
    if (saved >= 1 && saved <= 3)
      state.language_mode = static_cast<LanguageMode>(saved - 1);
  }
  LibraryPanel panel(&state);
  Theme theme;
  WNDCLASSEXW wc{sizeof(wc)};
  wc.lpfnWndProc = proc;
  wc.hInstance = module;
  wc.lpszClassName = cls;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  if (!RegisterClassExW(&wc))
    return -1;
  const auto monitor = MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST);
  MONITORINFO monitor_info{sizeof(monitor_info), {}, {}, 0};
  GetMonitorInfoW(monitor, &monitor_info);
  state.dpi = ImGui_ImplWin32_GetDpiScaleForMonitor(monitor);
  if (test_hook && test_hook->initial_scale > 0)
    state.dpi = test_hook->initial_scale;
  if (state.dpi <= 0)
    state.dpi = 1;
  auto outer_size = [&](float dpi) {
    RECT r{0, 0, LONG(std::round(width * dpi)),
            LONG(std::round(height * dpi))};
    wincompat::adjust_window_rect(&r,
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME,
        FALSE, WS_EX_DLGMODALFRAME, UINT(std::round(96 * dpi)));
    return SIZE{std::min(r.right - r.left,
                         monitor_info.rcWork.right - monitor_info.rcWork.left),
                 std::min(r.bottom - r.top,
                         monitor_info.rcWork.bottom - monitor_info.rcWork.top)};
  };
  const auto initial = outer_size(state.dpi);
  state.window =
      CreateWindowExW(WS_EX_DLGMODALFRAME, cls, title,
                      WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME,
                      monitor_info.rcWork.left, monitor_info.rcWork.top,
                      initial.cx, initial.cy,
                      owner, nullptr, module, &state);
  if (!state.window) {
    UnregisterClassW(cls, module);
    return -1;
  }
  if (!(test_hook && test_hook->initial_scale > 0)) {
    const float actual = wincompat::window_dpi(state.window) / 96.f;
    if (actual > 0 && actual != state.dpi) {
      state.dpi = actual;
      const auto resized = outer_size(actual);
      SetWindowPos(state.window, nullptr, 0, 0,
                   resized.cx, resized.cy,
                   SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
  }
  if (!state.create(test_hook && test_hook->software)) {
    DestroyWindow(state.window);
    UnregisterClassW(cls, module);
    return -1;
  }
  auto *previous = ImGui::GetCurrentContext();
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  auto &io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.LogFilename = nullptr;
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
  wchar_t windows[32768];
  GetWindowsDirectoryW(windows, 32768);
  state.font_path =
      (std::filesystem::path(windows) / L"Fonts/msyh.ttc").string();
  ImFontGlyphRangesBuilder glyph_builder;
  glyph_builder.AddText("全部重置 重置此参数");
  glyph_builder.AddText("对比视图 复合 原图 滑动 垂直 水平 拖动对比线");
  glyph_builder.AddRanges(io.Fonts->GetGlyphRangesChineseSimplifiedCommon());
  glyph_builder.AddText("预览 确定 取消 重置 交换颜色 将黑色映射到 "
                        "将白色映射到 着色量 语言 跟随 关于 关闭 适合 缩放 "
                        "版本 仅缩放预览 为一个图像像素对应屏幕像素。");
  glyph_builder.AddText(about_disclaimer);
  glyph_builder.AddText(about_author);
  glyph_builder.AddText(about_source);
  glyph_builder.AddText("无法打开浏览器。复制地址");
  glyph_builder.AddText("放大后拖动平移；双击居中。滚轮缩放；");
  glyph_builder.AddText("显示调整控件 左键拖动手柄调参拖动空白处平移预览");
  glyph_builder.AddText("左右拖动；Shift 加快 10 倍；Ctrl 放慢 10 倍；点击输入。");
  glyph_builder.AddText("取色 打开 PS 拾色器。点击缩览图或 PS 画布取色；Esc 或右键取消。此处无法取色，请点击缩览图或 PS 画布。");
  glyph_builder.AddText("吸管：点击后取色，或按住拖到目标后松开。支持缩览图、PS 画布和全屏幕；Esc 或右键取消。点击屏幕取色，或拖到目标后松开；Esc 或右键取消。此处无法读取颜色，请重试或按 Esc 取消。");
  glyph_builder.AddText("显示背景 当前图层和下方可见图层，不显示上方图层。背景暂不可用 背景为近似预览 调整图层、图层组及部分高级混合设置无法完整复现。");
  glyph_builder.AddText("交互快速预览 快速 精细 正在计算…");
  if (info)
    glyph_builder.AddText(info->name);
  if (localized_text)
    glyph_builder.AddText(localized_text);
  // Names are document content, not a fixed UI vocabulary. Add their actual
  // Unicode characters once before baking, including uncommon Chinese glyphs.
  for(const auto& layer:host_layers(host))glyph_builder.AddText(layer.name.c_str());
  glyph_builder.BuildRanges(&state.glyphs);
  bool win_ready = false, dx_ready = false;
  win_ready = ImGui_ImplWin32_Init(state.window);
  if (win_ready)
    dx_ready = ImGui_ImplDX11_Init(state.device, state.context);
  if (!dx_ready) {
    if (win_ready)
      ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    ImGui::SetCurrentContext(previous);
    DestroyWindow(state.window);
    UnregisterClassW(cls, module);
    return -1;
  }
  ImGui::StyleColorsDark();
  auto &s = ImGui::GetStyle();
  s.FrameRounding = 2;
  s.GrabRounding = 3;
  s.WindowPadding = {10, 10};
  s.FramePadding = {5, 3};
  s.ItemSpacing = {6, 4};
  s.FrameBorderSize = 1;
  s.WindowBorderSize = 0;
  s.ScrollbarSize = 12;
  state.base_style = s;
  theme.apply(state.window, host_brightness(host), true);
  if (!rebuild_scale(state, state.dpi, theme.colors())) {
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    ImGui::SetCurrentContext(previous);
    DestroyWindow(state.window);
    UnregisterClassW(cls, module);
    return -1;
  }
  center_on_owner(state.window, owner);
  const bool disabled = owner && IsWindowEnabled(owner);
  if (disabled)
    EnableWindow(owner, FALSE);
  INT_PTR result = IDCANCEL;
  ULONGLONG theme_time = 0;
  try {
    while (state.running) {
      MSG msg;
      while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
          PostQuitMessage(static_cast<int>(msg.wParam));
          state.running = false;
          break;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
      }
      if (!state.running)
        break;
      if (state.resize_w && state.resize_h) {
        state.context->OMSetRenderTargets(0, nullptr, nullptr);
        release(state.target);
        if (FAILED(state.swap->ResizeBuffers(0, state.resize_w, state.resize_h,
                                             DXGI_FORMAT_UNKNOWN, 0)) ||
            !state.render_target())
          throw 1;
        state.resize_w = state.resize_h = 0;
      }
      if (state.pending_dpi > 0) {
        if (state.pending_dpi != state.dpi &&
            !rebuild_scale(state, state.pending_dpi, theme.colors()))
          throw 1;
        state.pending_dpi = 0;
      }
      const auto now = GetTickCount64();
      if (now - theme_time >= 500) {
        theme.apply(state.window, host_brightness(host));
        style(theme.colors());
        theme_time = now;
      }
      ImGui_ImplDX11_NewFrame();
      ImGui_ImplWin32_NewFrame();
      if (test_hook && test_hook->before_frame)
        test_hook->before_frame(panel);
      const bool popup_was_open =
          ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId);
      ImGui::NewFrame();
      const bool picking_was_active=panel.picking_color();
      const auto stop_pick=[&]{
        state.color_pick.active=0;state.color_pick.clicked=false;
        state.color_pick.cancel=false;
        if(GetCapture()==state.window)ReleaseCapture();
        SetCursor(LoadCursorW(nullptr,IDC_ARROW));
      };
      if(picking_was_active) {
        if(state.color_pick.cancel || GetCapture()!=state.window ||
           ImGui::IsKeyPressed(ImGuiKey_Escape,false) || ImGui::IsMouseClicked(1))
          stop_pick();
        else if(state.color_pick.clicked) {
          state.color_pick.clicked=false;
          POINT point=state.color_pick.click;ScreenToClient(state.window,&point);
          double color[3]{};
          bool sampled=state.color_sampler.sample(float(point.x),float(point.y),color);
          if(!sampled) {
            // A full-screen eyedropper must sample what is actually visible,
            // including other apps and PS chrome. The legacy host SamplePoint
            // may enter its own interactive sampling mode outside image areas.
            sampled=test_hook&&test_hook->screen_sample?
              test_hook->screen_sample(state.color_pick.click,color):screen_sample_rgb(state.color_pick.click,color);
          }
          if(sampled && !state.color_pick.cancel) {
            state.color_pick.ready=state.color_pick.active;
            for(int k=0;k<3;++k)state.color_pick.rgb[k]=color[k];
            stop_pick();
          } else state.color_pick.error=true;
        }
      }
      ImGui::SetNextWindowPos({0, 0});
      ImGui::SetNextWindowSize(io.DisplaySize);
      ImGui::Begin("##filter", nullptr,
                   ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                       ImGuiWindowFlags_NoSavedSettings |
                       ImGuiWindowFlags_NoScrollbar |
                       ImGuiWindowFlags_NoScrollWithMouse);
      panel.items.clear();
      ImGui::BeginDisabled(picking_was_active);
      if (info) {
        if (panel.button("about", "关于 / About", 70 * panel.scale()))
          ImGui::OpenPopup(
              (panel.text("关于 / About") + "###plugin-about").c_str());
        ImGui::SameLine();
      }
      // Both languages are already in the font atlas. Switching changes labels
      // in this frame, without resetting controls or rebuilding the preview.
      const float language_width = 155 * panel.scale();
      const auto label = "语言 / Language";
      ImGui::SetCursorPosX(
          std::max(ImGui::GetCursorPosX(),
                   ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x -
                       language_width - ImGui::CalcTextSize(label).x -
                       ImGui::GetStyle().ItemSpacing.x));
      ImGui::AlignTextToFramePadding();
      ImGui::TextUnformatted(label);
      ImGui::SameLine();
      ImGui::SetNextItemWidth(language_width);
      constexpr const char *languages[] = {"跟随 PS / Auto", "中文", "English"};
      const bool language_open = ImGui::BeginCombo(
          "##ui-language", languages[static_cast<int>(state.language_mode)]);
      panel.mark("language");
      if (language_open) {
        for (int i = 0; i < 3; ++i) {
          if (ImGui::Selectable(languages[i],
                                static_cast<int>(state.language_mode) == i)) {
            state.language_mode = static_cast<LanguageMode>(i);
            if (state.preference_window)
              SetPropW(state.preference_window, language_property,
                       reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(i + 1)));
          }
          panel.mark(("language/item/" + std::to_string(i)).c_str());
        }
        ImGui::EndCombo();
      }
      ImGui::Separator();
      state.numeric_escape = false;
      draw(panel);
      if (info)
        about_popup(panel, *info);
      ImGui::EndDisabled();
      ImGui::End();
      panel.items["color.pick.active"]={panel.picking_color()?1.f:0.f,state.color_pick.error?1.f:0.f,0,0};
      if(panel.picking_color()) {
        ImGui::SetNextWindowPos({io.DisplaySize.x*.5f,8*panel.scale()},ImGuiCond_Always,{.5f,0});
        ImGui::SetNextWindowSizeConstraints({0,0},{std::max(100.f,io.DisplaySize.x-24*panel.scale()),FLT_MAX});
        ImGui::Begin("##color-pick-hint",nullptr,ImGuiWindowFlags_NoDecoration|
          ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoInputs|
          ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoFocusOnAppearing);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+io.DisplaySize.x-48*panel.scale());
        ImGui::TextUnformatted(panel.text(state.color_pick.error?
          "此处无法读取颜色，请重试或按 Esc 取消。 / Cannot read a color here; retry or press Esc to cancel.":
          "点击屏幕取色，或拖到目标后松开；Esc 或右键取消。 / Click anywhere or drag and release to pick; Esc or right-click cancels.").c_str());
        ImGui::PopTextWrapPos();ImGui::End();
        SetCursor(state.color_pick.cursor);
      }
      if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !picking_was_active && !state.numeric_escape && !popup_was_open &&
          !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId))
        panel.close(false);
      ImGui::Render();
      const auto c = theme.colors().bg;
      float clear[] = {GetRValue(c) / 255.f, GetGValue(c) / 255.f,
                       GetBValue(c) / 255.f, 1};
      state.context->OMSetRenderTargets(1, &state.target, nullptr);
      state.context->ClearRenderTargetView(state.target, clear);
      ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
      ++state.frames;
      if (test_hook && test_hook->tick)
        test_hook->tick(panel);
      if (FAILED(state.swap->Present(1, 0)))
        throw 1;
      if (state.frames == 1) {
        ShowWindow(state.window, SW_SHOW);
        SetForegroundWindow(state.window);
      }
      MsgWaitForMultipleObjectsEx(0, nullptr, 8, QS_ALLINPUT,
                                  MWMO_INPUTAVAILABLE);
    }
    result = state.accept ? IDOK : IDCANCEL;
  } catch (const std::exception &e) {
    if (test_hook)
      test_hook->error = e.what();
    result = -1;
  } catch (...) {
    if (test_hook)
      test_hook->error = "Graphics or UI failure";
    result = -1;
  }
  state.color_pick.active=0;
  if(GetCapture()==state.window)ReleaseCapture();
  ImGui_ImplDX11_Shutdown();
  ImGui_ImplWin32_Shutdown();
  ImGui::DestroyContext();
  ImGui::SetCurrentContext(previous);
  if (disabled) {
    EnableWindow(owner, TRUE);
    SetActiveWindow(owner);
  }
  DestroyWindow(state.window);
  UnregisterClassW(cls, module);
  return result;
}

INT_PTR run_filter_panel(HINSTANCE module, HWND owner, FilterRecord* host, const wchar_t* title,
                         int width, int height, const std::function<void(LibraryPanel&)>& draw,
                         const char* localized_text, const PluginInfo* info) {
  return run_library_panel(module, owner, host, title, std::max(width, 940), std::max(height, 720),
                           draw, localized_text, info);
}
} // namespace psui
