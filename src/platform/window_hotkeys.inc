// Shared hotkey actions; included inside each window backend.
/* Hotkey h's action (gt3pc.ini [Hotkeys], input_map.h; defaults in the
 * comments): its key going down (repeat: a held key's repeat), or a device's
 * press (press_hotkey: never a repeat). */
void run_hotkey(HWND hwnd, int h, bool repeat)
{
    switch (h) {
    case input_map::kHotTextureMenu:
        /* PC (2026-11-13): F10, not repeated: the texture interface
         * (texture_menu.h), which takes its own keys only */
        if (!repeat) {
            system_menu::hide();
            settings_menu::hide();
            texture_menu::toggle();
        }
        break;
    case input_map::kHotTextureToggle:
        /* PC (2026-11-13): F12, not repeated: the replacement textures off /
         * on (texture_menu.h) */
        if (!repeat)
            texture_menu::replace_key();
        break;
    case input_map::kHotTextureRefresh:
        /* PC (2026-11-13): Ctrl+F10, not repeated: the texture folders read
         * again (texture_menu.h) */
        if (!repeat)
            texture_menu::refresh_key();
        break;
    case input_map::kHotScreenshot:
        /* PC (2026-11-15): F1, not repeated: a screenshot of the next picture
         * (screenshot.h), the menus shown too (they are not in it) */
        if (!repeat)
            screenshot::request();
        break;
    case input_map::kHotSettingsMenu:
        /* F2, not repeated: the settings menu, which takes the keys while it
         * is shown (the game's held keys let go) */
        if (!repeat) {
            texture_menu::hide();           /* PC (2026-11-13) */
            system_menu::hide();
            settings_menu::toggle();
            clear_keys();
        }
        break;
    case input_map::kHotPause:
        /* F5 (repeats too): pause / one tick; F6: run again (frame_step.h);
         * with the settings menu shown too */
        frame_step::key_step();
        break;
    case input_map::kHotResume:
        if (!repeat)
            frame_step::key_resume();
        break;
    case input_map::kHotFullscreen:
        /* Alt+Enter, not repeated: windowed <-> full screen */
        if (!repeat) {
            settings::DisplayMode to = settings::DisplayMode::windowed;
            if (cur_mode() == settings::DisplayMode::windowed) {
                to = settings::display().mode;
                if (to == settings::DisplayMode::windowed)
                    to = settings::DisplayMode::borderless;
            }
            g_request = (int)to;
        }
        break;
    case input_map::kHotFrameMonitor:
        /* F3, not repeated: the frame time monitor (the menus shown too) */
        if (!repeat)
            frame_monitor::toggle();
        break;
    case input_map::kHotDebugCamera:
        /* F7, not repeated: the debug camera, in a race (debug_camera.h) */
        if (!repeat) {
            debug_camera::key();
            update_mouse(hwnd, false);
        }
        break;
    case input_map::kHotFlickerCapture:
    case input_map::kHotTrace:
    case input_map::kHotFrameCapture:
        /* F8 / F9 / F11, not repeated: the debug captures' (take_hotkey) */
        if (!repeat)
            g_hotPressed[h] = 1;
        break;
    case input_map::kHotSystemMenu:
        /* Esc, not repeated: the Esc menu (Back, Restart, Exit), which takes
         * the keys as the settings menu does */
        if (!repeat) {
            system_menu::toggle();
            clear_keys();
        }
        break;
    case input_map::kHotSongMenu:
        /* PC: M / Select, not repeated: the race's song changer
         * (song_osd.h); Comma / D-pad up, Period / D-pad down: its previous
         * / next song while it is open */
        if (!repeat)
            song_osd::toggle();
        break;
    case input_map::kHotPreviousSong:
    case input_map::kHotNextSong:
        if (!repeat)
            song_osd::step(h == input_map::kHotNextSong ? 1 : -1);
        break;
    case input_map::kHotCalibrationUp:
    case input_map::kHotCalibrationDown:
        /* PC (2026-11-08): the cockpit camera's calibration (cockpit_osd.h),
         * while it is on: Up / Down the axis, Left / Right a step of it (a
         * held key's repeats step on), F4 save, Delete cancel, 0 the axis
         * to 0 */
        if (!repeat)
            cockpit_osd::axis_key(h == input_map::kHotCalibrationDown ? 1 : -1);
        break;
    case input_map::kHotCalibrationLeft:
    case input_map::kHotCalibrationRight:
        cockpit_osd::adjust_key(h == input_map::kHotCalibrationRight ? 1 : -1);
        break;
    case input_map::kHotCalibrationSave:
    case input_map::kHotCalibrationCancel:
    case input_map::kHotCalibrationReset:
        if (!repeat) {
            if (h == input_map::kHotCalibrationSave)
                cockpit_osd::save_key();
            else if (h == input_map::kHotCalibrationCancel)
                cockpit_osd::cancel_key();
            else
                cockpit_osd::reset_key();
        }
        break;
    }
}

/* PC: a panel's hotkey (the song changer's, the calibration's): the menus'
 * own while one is shown. */
bool panel_hotkey(int h)
{
    return h == input_map::kHotSongMenu || h == input_map::kHotPreviousSong || h == input_map::kHotNextSong ||
           input_map::hotkey_shares_keys(h);
}

