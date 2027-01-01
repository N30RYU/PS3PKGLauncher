/*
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

#include "globals.h"
#include "system_includes.h"
#include "xml.h"

#include "defs.h"
#include "folders.h"
#include "funcs.h"
#include "helpers.h"

#include <algorithm>
#include "toolbox_internal.h"

#ifdef __PROSPERO__

static std::string folder_games(const std::vector<std::string> &titles) {
  constexpr size_t kShown = 4;
  std::string text =
      std::to_string(titles.size()) + (titles.size() == 1 ? " game" : " games");

  for (size_t i = 0; i < titles.size() && i < kShown; i++)
    text += (i ? ", " : " · ") + titles[i];

  if (titles.size() > kShown)
    text += " +" + std::to_string(titles.size() - kShown);

  return text;
}

std::string folder_pick_xml() {
  XMLDocument doc;
  XMLElement *list = begin_settings_doc(doc, "id_folder_pick", "Add to Folder");
  std::vector<FolderSummary> folders = folder_list();

  add_row(doc, list, "button", std::string(kFolderPickPrefix) + "new",
          "Add to New Folder", "", "folder_add");

  bool any = false;

  for (const FolderSummary &folder : folders)
    any = any || folder_matches_pick(folder);

  if (any)
    add_label(doc, list, "id_folder_existing", "Add to Existing Folder");

  for (size_t i = 0; i < folders.size(); i++) {
    if (!folder_matches_pick(folders[i]))
      continue;

    XMLElement *row =
        add_row(doc, list, "link", kFolderPickPrefix + std::to_string(i),
                folders[i].name, folder_games(folders[i].titles), "folder");

    row->SetAttribute("file",
                      (kFolderSortFile + std::to_string(i) + ".xml").c_str());
  }

  return print_settings_doc(doc);
}

static std::string appmeta_icon(const std::string &title) {
  return doubled_slashes("/user/appmeta/" + title + "/icon0.png");
}

static std::string title_name(const std::string &title) {
  static std::map<std::string, std::string> names;

  if (!names.count(title)) {
    for (const InstalledTitle &known : read_title_list())
      names[known.id] = known.name;

    if (!names.count(title) || names[title].empty())
      names[title] = title;
  }

  return names[title];
}

std::string folder_edit_xml() {
  XMLDocument doc;
  FolderDraftView draft = folder_draft();
  XMLElement *list =
      begin_settings_doc(doc, "id_folder_edit", "Edit Folder");

  if (!draft.active || !draft.edit) {
    add_label(doc, list, "id_folder_edit_inactive",
              "No folder is currently selected for editing.");
    return print_settings_doc(doc);
  }

  add_label(doc, list, "id_folder_edit_name",
            "Folder: " + draft.folder);

  add_row(doc, list, "button", "id_folder_edit_rename",
          "Rename Folder", draft.folder, nullptr);

  add_row(doc, list, "button", "id_folder_edit_open_games",
          "Edit Games", "Manage, rename and reorder games", nullptr);

  add_row(doc, list, "button", "id_folder_edit_change_image",
          "Change Folder Image", "Choose an image from USB or internal storage",
          nullptr);

  add_row(doc, list, "button", "id_folder_edit_delete",
          "Delete Folder",
          "Deletes only this virtual folder. Installed games are not deleted.",
          nullptr);

  add_label(doc, list, "id_folder_edit_games",
            std::to_string(draft.titles.size()) +
                (draft.titles.size() == 1 ? " game" : " games"));

  return print_settings_doc(doc);
}

std::string folder_games_xml() {
  XMLDocument doc;
  FolderDraftView draft = folder_draft();
  XMLElement *list =
      begin_settings_doc(doc, "id_folder_games", "Edit Games");

  if (!draft.active || !draft.edit) {
    add_label(doc, list, "id_folder_games_inactive",
              "No folder is currently selected for editing.");
    return print_settings_doc(doc);
  }

  add_label(doc, list, "id_folder_games_folder",
            "Folder: " + draft.folder);

  const auto custom_names = load_title_names();

  for (size_t i = 0; i < draft.titles.size(); i++) {
    const std::string &title = draft.titles[i];
    auto custom = custom_names.find(title);
    const std::string display =
        custom != custom_names.end() ? custom->second : title_name(title);

    XMLElement *row =
        add_row(doc, list, "button",
                "id_folder_game_" + std::to_string(i),
                display, title, nullptr);
    row->SetAttribute("icon", appmeta_icon(title).c_str());
  }

  add_row(doc, list, "button", "id_folder_games_save",
          "Save Changes", "Save the current folder game list", nullptr);

  return print_settings_doc(doc);
}

std::string folder_game_xml() {
  XMLDocument doc;
  FolderDraftView draft = folder_draft();
  const std::string selected = folder_game_selected();
  XMLElement *list =
      begin_settings_doc(doc, "id_folder_game", "Edit Game");

  if (!draft.active || !draft.edit || selected.empty()) {
    add_label(doc, list, "id_folder_game_inactive",
              "No game is currently selected.");
    return print_settings_doc(doc);
  }

  auto it = std::find(draft.titles.begin(), draft.titles.end(), selected);

  if (it == draft.titles.end()) {
    add_label(doc, list, "id_folder_game_missing",
              "The selected game is no longer in this folder.");
    return print_settings_doc(doc);
  }

  const auto custom_names = load_title_names();
  auto custom = custom_names.find(selected);
  const std::string display =
      custom != custom_names.end() ? custom->second : title_name(selected);

  add_label(doc, list, "id_folder_game_name", display);
  add_label(doc, list, "id_folder_game_titleid", selected);
  add_label(doc, list, "id_folder_game_position",
            "Position: " +
                std::to_string(std::distance(draft.titles.begin(), it) + 1) +
                " / " + std::to_string(draft.titles.size()));

  add_row(doc, list, "button", "id_folder_game_rename",
          "Rename Game", "Set a custom game name", nullptr);

  add_row(doc, list, "button", "id_folder_game_restore",
          "Restore Game", "Restore original name and preserve custom image", nullptr);

  add_row(doc, list, "button", "id_folder_game_change_image",
          "Change Game Image", "Choose a PNG from USB or internal storage", nullptr);

  add_row(doc, list, "button", "id_folder_game_move_up",
          "Move Up", "Move this game one position up", nullptr);

  add_row(doc, list, "button", "id_folder_game_move_down",
          "Move Down", "Move this game one position down", nullptr);

  add_row(doc, list, "button", "id_folder_game_remove",
          "Remove from Folder", "Remove this game from the current folder", nullptr);

  return print_settings_doc(doc);
}


std::string folder_image_xml() {
  XMLDocument doc;
  XMLElement *list =
      begin_settings_doc(doc, "id_folder_image", "Choose Image");

  add_label(doc, list, "id_folder_image_sources",
            "Internal images are loaded automatically.");

  add_row(doc, list, "button", "id_folder_image_add_usb",
          "Add USB Images", "Append valid PNG files from USB0-USB7", nullptr);

  std::vector<std::string> images = folder_image_files();

  if (images.empty()) {
    add_label(doc, list, "id_folder_image_empty",
              "Choose a source containing valid PNG images.");
  } else {
    add_label(doc, list, "id_folder_image_files",
              std::to_string(images.size()) + " PNG image(s)");

    for (size_t i = 0; i < images.size(); i++) {
      const std::string &path = images[i];
      const size_t slash = path.find_last_of('/');
      const std::string name =
          slash == std::string::npos ? path : path.substr(slash + 1);

      struct stat file_stat {};
      const bool has_stat = stat(path.c_str(), &file_stat) == 0;
      uint32_t width = 0, height = 0;
      int fd = open(path.c_str(), O_RDONLY);
      uint8_t header[24] = {};
      if (fd >= 0) {
        const ssize_t got = read(fd, header, sizeof(header));
        close(fd);
        if (got == (ssize_t)sizeof(header) &&
            !memcmp(header, "\\x89PNG\\r\\n\\x1a\\n", 8)) {
          width = (uint32_t(header[16]) << 24) |
                  (uint32_t(header[17]) << 16) |
                  (uint32_t(header[18]) << 8) | header[19];
          height = (uint32_t(header[20]) << 24) |
                   (uint32_t(header[21]) << 16) |
                   (uint32_t(header[22]) << 8) | header[23];
        }
      }

      std::string origin =
          path.find(DATA_DIR "PS5 Folder Manager/images/") == 0
              ? "Internal"
              : (path.starts_with("/mnt/usb") && path.size() > 8
                     ? "USB" + path.substr(8, 1)
                     : "External");
      std::string details = origin;
      if (width && height)
        details += " · " + std::to_string(width) + "×" +
                   std::to_string(height);
      if (has_stat)
        details += " · " + human_size((uint64_t)file_stat.st_size);

      XMLElement *row =
          add_row(doc, list, "button",
                  "id_folder_image_file_" + std::to_string(i),
                  name, details, nullptr);
      row->SetAttribute("icon", path.c_str());
    }
  }

  return print_settings_doc(doc);
}

std::string folder_order_xml() {
  XMLDocument doc;
  XMLElement *list =
      begin_settings_doc(doc, "id_folder_order", "Edit Folder Order");
  const std::vector<FolderSummary> folders = folder_list();

  add_label(doc, list, "id_folder_order_hint",
            "Use L1/R1 to move folders. Changes are saved immediately.");

  for (size_t i = 0; i < folders.size(); ++i) {
    const FolderSummary &folder = folders[i];
    XMLElement *row =
        add_row(doc, list, "button",
                std::string(kFolderOrderPrefix) + std::to_string(i),
                folder.name,
                std::to_string(folder.titles.size()) +
                    (folder.titles.size() == 1 ? " game" : " games"),
                nullptr);
    const std::string icon = folder_icon(folder.titles, folder.name);
    if (!icon.empty())
      row->SetAttribute("icon", icon.c_str());
  }

  return print_settings_doc(doc);
}

std::string folder_sort_xml() {
  XMLDocument doc;
  FolderDraftView draft = folder_draft();
  XMLElement *list =
      begin_settings_doc(doc, kFolderSortPage,
                         draft.edit ? "Edit Folder" : "Add to Existing Folder");

  if (!draft.active) {
    add_label(doc, list, "id_folder_draft_none",
              "Choose the game again with Add to Folder in its Options menu.");
    return print_settings_doc(doc);
  }

  for (size_t i = 0; i < draft.titles.size(); i++) {
    const std::string &title = draft.titles[i];
    std::string second = title + (title == draft.added ? " · New" : "");
    XMLElement *row =
        add_row(doc, list, "button", kFolderSlotPrefix + std::to_string(i),
                title_name(title), second, nullptr);

    row->SetAttribute("icon", appmeta_icon(title).c_str());
  }

  return print_settings_doc(doc);
}

#endif
