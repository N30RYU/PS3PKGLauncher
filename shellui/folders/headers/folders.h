/*
Copyright (C) 2025 etaHEN / LightningMods
Copyright (C) 2026 ItsJokerZz

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the
Free Software Foundation; either version 3, or (at your option) any
later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; see the file COPYING. If not, see
<http://www.gnu.org/licenses/>.
*/

#pragma once

#ifdef __PROSPERO__

struct MonoImage;

bool hook_rn_scripts(MonoImage *image);
bool home_folders_active();
bool rn_scripts_adopted();

enum class FolderUri { NotOurs, Done, OpenRename, OpenPick, OpenEdit, OpenImage, OpenDelete, OpenOrder };
enum class FolderMenuStep { None, Start, Drop };

struct FolderOption {
  std::string id, label, url;
};

struct FolderSummary {
  std::string name;
  std::vector<std::string> titles;
};

struct FolderDraftView {
  bool active = false;
  int slot = -1;
  std::string folder;
  std::string added;
  std::vector<std::string> titles;
  bool edit = false;
};

inline constexpr char kFolderPickPage[] = "folder_pick";
inline constexpr char kFolderEditPage[] = "folder_edit";
inline constexpr char kFolderGamesPage[] = "folder_games";
inline constexpr char kFolderGamePage[] = "folder_game";
inline constexpr char kFolderImagePage[] = "folder_image";
inline constexpr char kFolderOrderPage[] = "folder_order";
inline constexpr char kFolderOrderKey[] = "folder_order";
inline constexpr char kFolderOrderPrefix[] = "id_folder_order_";
inline constexpr char kFolderImageKey[] = "folder_image";
inline constexpr char kFolderGamesKey[] = "folder_games";
inline constexpr char kFolderGameKey[] = "folder_game";
inline constexpr char kFolderPickPrefix[] = "id_folder_pick_";
inline constexpr char kFolderSortKey[] = "folder_sort";
inline constexpr char kFolderEditKey[] = "folder_edit";
inline constexpr char kFolderSortPage[] = "id_folder_sort_page";
inline constexpr char kFolderSortFile[] = "folder_sort_";
inline constexpr char kFolderSlotPrefix[] = "id_folder_slot_";
inline constexpr char kScriptGlobal[] =
    "(typeof globalThis !== \"undefined\" ? globalThis : this)";

std::string folder_text(const char *key);
std::vector<FolderOption> folder_options(const std::string &title);
FolderUri handle_folder_uri(const std::string &uri);
FolderMenuStep folder_menu_step(const std::string &title,
                                std::string *folder_title);
void remember_folder_options(const std::string &title);
std::vector<FolderSummary> folder_list();
bool folder_order_move(const std::string &safe_name, int delta);
std::string folder_order_xml();
void pick_new_folder();
void folder_draft_begin(int slot);
FolderDraftView folder_draft();
int folder_draft_swap(int slot, int delta);
bool folder_game_select(int slot);
std::string folder_game_selected();
bool folder_game_move(int delta);
bool folder_game_remove();
bool folder_game_restore_selected();
bool folder_edit_save();
bool folder_delete_prepare();
bool folder_delete_confirm();
void folder_delete_cancel();
void poll_folder_delete();
void open_folder_delete_prompt();
bool folder_image_begin_game(const std::string &title);
bool folder_image_begin_folder();
bool folder_image_begin_folder(const std::string &name);
void folder_image_set_source(int usb_index);
void folder_image_add_usb(int usb_index);
std::vector<std::string> folder_image_files();
bool folder_image_select(size_t index);
bool folder_image_restore();

bool folder_draft_commit();
void close_folder_pages(int pages);
void request_search_keyboard(const std::string &current);
int take_search_result(std::string &text);
void run_pending_folder_edit();
std::string folder_icon(const std::vector<std::string> &titles,
                        const std::string &folder_name);
std::string folder_custom_name(const std::string &name);
bool valid_png(const std::string &path);
void folder_note_spaces(const std::string &text);
bool folder_matches_pick(const FolderSummary &folder);
void folder_icons_prune(const std::vector<std::string> &keep);
std::string home_folders_data(unsigned *version = nullptr);
std::string title_versions_data(bool fresh);
std::string home_folders_update(unsigned instance, unsigned seen,
                                unsigned seen_icons, unsigned *version);
void home_folders_synced(unsigned version);
void refresh_home_folders();
void push_title_names();
bool close_settings_page();
bool settings_page_open();
void folder_edit_rename();
std::string folder_sort_xml();
std::string folder_pick_xml();
std::string folder_edit_xml();
std::string folder_games_xml();
std::string folder_game_xml();
std::string folder_image_xml();

#endif
