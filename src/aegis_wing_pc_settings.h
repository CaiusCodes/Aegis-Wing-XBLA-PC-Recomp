#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>

#include <imgui.h>
#include <rex/ui/imgui_dialog.h>

class AegisWingPcSettingsDialog final : public rex::ui::ImGuiDialog {
 public:
  explicit AegisWingPcSettingsDialog(rex::ui::ImGuiDrawer* drawer);

  void Open();
  void Close();
  void ShowHelpOptionsLabels();
  void HideHelpOptionsLabels();
  void CloseHelpOptionsLabels();
  void ShowPauseMenuLabels();
  void HidePauseMenuLabels();
  // Hides the pause captions and cancels any scheduled re-show.
  void ClearPauseMenuLabels();
  void SchedulePauseMenuLabels(double delay_seconds);
  // Testing (aw_test_script "Display"): the Display page, when Settings is open.
  void TestOpenDisplayPage() {
    if (visible_ && !closing_ && !keys_page_) OpenDisplayPage();
  }
  // Testing (aw_test_script "KeysPage"): the Keyboard page, from the main page.
  void TestOpenKeysPage() {
    if (visible_ && !closing_ && !keys_page_ && !display_page_) OpenKeysPage();
  }
  // Testing (aw_test_script "UpdatesRow"): highlights Check for Updates.
  void TestSelectUpdatesRow();
  // Testing (aw_test_script "VSyncRow"): highlights VSync on the Display page.
  void TestSelectVSyncRow();

 // This dialog lives all game (it also keeps the menu mouse mode, the
  // version label and the title prompt up to date). Closed, it only needs to
  // draw with the game's own frames; the window repainting at the display's
  // full rate for it cost CPU for nothing (160 presents/s for a 60 fps game).
  // Open, it repaints continuously for smooth hover and typing.
  bool WantsContinuousRedraw() const override { return visible_; }

 protected:
  void OnDraw(ImGuiIO& io) override;

 private:
  void ChangeSelectedSetting(int direction);
  // "vX.Y.Z" in the main menu's bottom-left corner while it is in front.
  void DrawVersionLabel(ImGuiIO& io);

  // Player Name row: step through the preset list, or type a name.
  void StepPlayerName(int direction);
  void BeginNameEdit();
  void EndNameEdit(bool keep);
  // Typing, Backspace, Enter and Esc while the name is being edited.
  void UpdateNameEdit(ImGuiIO& io);

  // Display page: the display and performance rows.
  void OpenDisplayPage();
  void CloseDisplayPage();
  void StepRow(int direction);

  // Keyboard Controls page: the keyboard binds of the controller buttons.
  void OpenKeysPage();
  void CloseKeysPage();
  void ActivateKeyCell(int cell);
  void AssignKey(int cell, const std::string& key);
  bool CaptureKey(std::string* key);
  void UpdateKeysPage(uint32_t gamepad_pressed);
  void DrawKeysPage(ImGuiIO& io, ImDrawList* draw_list, float scale, ImVec2 offset,
                    ImFont* regular_font, ImFont* bold_font);

  // The native Settings scene under this panel acts on the A keystroke (save
  // and close) and the game reads every bound key, so while the Player Name
  // row is selected A and Start are kept from the game, and while a name is
  // being typed nothing reaches it. Read on the game's input threads through
  // the input system's filters (registered once, on first draw).
  enum GuestInputBlock : int { kBlockNone = 0, kBlockConfirm = 1, kBlockAll = 2 };
  static GuestInputBlock CurrentGuestInputBlock();
  void EnsureGuestInputFilters();
  void UpdateGuestInputBlock();
  inline static std::atomic<int> guest_input_block_{kBlockNone};
  // Keys typed into the name can still sit in the input queue just after the
  // edit ends; keep everything from the game until this time (steady clock
  // ticks).
  inline static std::atomic<int64_t> block_all_until_{0};
  bool guest_filters_registered_ = false;

  std::string player_name_;
  bool editing_name_ = false;
  std::string name_edit_;

  bool display_page_ = false;
  bool keys_page_ = false;
  int key_cell_ = 0;
  int capturing_cell_ = -1;    // the cell waiting for its new key, -1 none
  bool capture_armed_ = false; // the key that started the capture is released
  std::string keys_note_;      // what the last change did
  bool suppress_click_ = false; // this frame's click was taken as a key
  std::chrono::steady_clock::time_point name_edit_started_{};

  bool visible_ = false;
  bool help_options_context_active_ = false;
  bool help_options_labels_visible_ = false;
  bool pause_menu_labels_visible_ = false;
  bool request_focus_ = false;
  bool closing_ = false;
  int selected_row_ = 0;
  int sound_volume_ = 100;
  int music_volume_ = 100;
  int display_mode_ = 0;
  int upscaling_ = 0;
  int render_scale_ = 1;
  int anti_aliasing_ = 0;
  int resolution_ = 1;
  int vsync_mode_ = 1;  // 0 Off, 1 On, 2 G-Sync / FreeSync
  bool show_fps_ = false;
  uint32_t previous_gamepad_buttons_ = 0;
  uint32_t previous_help_gamepad_buttons_ = 0;
  // Host captions follow the game's front scene (AegisWingApp::FrontScene).
  uint32_t help_front_ = 0;      // the Help & Options scene, learnt while its captions show
  bool help_back_pending_ = false;  // B left a Help child page: captions wait for Help
  uint32_t help_back_from_ = 0;     // the child page in front when B was pressed
  std::chrono::steady_clock::time_point help_back_deadline_{};
  uint32_t closing_front_ = 0;      // the Settings scene when leaving it began
  uint32_t caption_front_ = 0;      // the front scene when it last changed, and when
  std::chrono::steady_clock::time_point caption_front_since_{};
  bool pause_labels_pending_ = false;
  std::chrono::steady_clock::time_point pause_labels_show_at_{};
  uint32_t previous_confirm_gamepad_buttons_ = 0;
};
