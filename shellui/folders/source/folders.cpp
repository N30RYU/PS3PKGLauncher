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

#include "json.h"

#include "errors.h"
#include "globals.h"
#include "ipc.h"
#include "log.h"
#include "sdk_defs.h"
#include "system.h"
#include "system_includes.h"

#include "defs.h"
#include "folders.h"
#include "funcs.h"
#include "helpers.h"
#include "nav_patch.h"
#include "process.h"
#include "shellui_hooks.h"
#include "ui.h"
#include "utilities.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <cerrno>
#include <atomic>
#include <chrono>
#include <sys/stat.h>
#include <map>
#include <mutex>
#include <set>
#include <unistd.h>

#ifdef __PROSPERO__

using json = nlohmann::json;

extern "C" int sceSystemServiceParamGetInt(int param_id, int *value);

namespace {
constexpr char kUriPrefix[] = NAME "?Folder";
constexpr size_t kMaxFolders = 16;
constexpr size_t kMaxTitles = 64;
constexpr size_t kMaxNameBytes = 32;
constexpr auto kOptionsWindow = std::chrono::seconds(3);
constexpr auto kMenuBuildWindow = std::chrono::seconds(1);
constexpr auto kSyncWindow = std::chrono::seconds(5);
constexpr auto kInstalledCheck = std::chrono::seconds(3);
constexpr auto kPickWindow = std::chrono::minutes(5);
constexpr int kPageCloseFrames = 30;
constexpr int kNewFolderKeyboardFrames = 45;
constexpr char kHomeUri[] = "pshomeui:navigateToHome";

using Folder = FolderSummary;

std::mutex folders_lock;
std::mutex spaces_lock;
std::map<std::string, char> title_spaces;
std::string options_title;
std::chrono::steady_clock::time_point options_time;
std::string active_menu_title;
std::chrono::steady_clock::time_point menu_until;
std::string new_folder_title;
std::string pick_title;
std::chrono::steady_clock::time_point pick_time;
bool go_home = false;
bool leave_folder = false;
int close_pages = 0;
int close_wait = 0;
FolderDraftView draft;
static int folder_image_target = 0; // 1 = juego, 2 = carpeta
static std::string folder_image_target_id;
static std::string folder_image_source;
static std::vector<std::string> folder_image_entries;

std::string selected_folder_game;
std::string pending_folder_delete;
unsigned folders_version = 1;
bool sync_pending = false;
std::map<unsigned, std::string> running_sync_state;
std::chrono::steady_clock::time_point sync_deadline;
std::mutex search_lock;
std::string search_initial;
std::string search_result;
int search_state = -1;

std::string folder_text_impl(const char *key) {
  struct Translation {
    const char *key;
    const char *en;
    const char *es;
    const char *fr;
    const char *it;
    const char *de;
  };
  static constexpr Translation catalogue[] = {
      {"add_folder", "Add to Folder", "Añadir a carpeta", "Ajouter au dossier", "Aggiungi alla cartella", "Zu Ordner hinzufügen"},
      {"add_new_folder", "Add to New Folder", "Añadir a nueva carpeta", "Ajouter à un nouveau dossier", "Aggiungi a nuova cartella", "Zu neuem Ordner hinzufügen"},
      {"add_existing_folder", "Add to Existing Folder", "Añadir a carpeta existente", "Ajouter à un dossier existant", "Aggiungi a cartella esistente", "Zu vorhandenem Ordner hinzufügen"},
      {"change_image", "Change Image", "Cambiar imagen", "Changer l’image", "Cambia immagine", "Bild ändern"},
      {"change_folder_image", "Change Folder Image", "Cambiar imagen de carpeta", "Changer l’image du dossier", "Cambia immagine cartella", "Ordnerbild ändern"},
      {"rename", "Rename", "Renombrar", "Renommer", "Rinomina", "Umbenennen"},
      {"rename_folder", "Rename Folder", "Renombrar carpeta", "Renommer le dossier", "Rinomina cartella", "Ordner umbenennen"},
      {"delete_folder", "Delete Folder", "Eliminar carpeta", "Supprimer le dossier", "Elimina cartella", "Ordner löschen"},
      {"edit_folder_order", "Edit Folder Order", "Ordenar carpetas", "Réorganiser les dossiers", "Riordina cartelle", "Ordnerreihenfolge ändern"},
      {"remove_from_folder", "Remove from Folder", "Quitar de la carpeta", "Retirer du dossier", "Rimuovi dalla cartella", "Aus Ordner entfernen"},
      {"choose_image", "Choose Image", "Elegir imagen", "Choisir une image", "Scegli immagine", "Bild auswählen"},
      {"internal_images_auto", "Internal images are loaded automatically.", "Las imágenes internas se cargan automáticamente.", "Les images internes sont chargées automatiquement.", "Le immagini interne vengono caricate automaticamente.", "Interne Bilder werden automatisch geladen."},
      {"add_usb_images", "Add USB Images", "Añadir imágenes USB", "Ajouter des images USB", "Aggiungi immagini USB", "USB-Bilder hinzufügen"},
      {"no_images", "No valid PNG images found.", "No se encontraron imágenes PNG válidas.", "Aucune image PNG valide trouvée.", "Nessuna immagine PNG valida trovata.", "Keine gültigen PNG-Bilder gefunden."},
      {"use_l1_r1", "Use L1/R1 to move folders. Changes are saved immediately.", "Usa L1/R1 para mover carpetas. Los cambios se guardan al instante.", "Utilisez L1/R1 pour déplacer les dossiers. Les changements sont enregistrés immédiatement.", "Usa L1/R1 per spostare le cartelle. Le modifiche vengono salvate subito.", "Mit L1/R1 Ordner verschieben. Änderungen werden sofort gespeichert."},
      {"select_image", "Select Image", "Seleccionar imagen", "Sélectionner l’image", "Seleziona immagine", "Bild auswählen"},
      {"back", "Back", "Volver", "Retour", "Indietro", "Zurück"},
      {"restore_original", "Restore Original", "Restaurar original", "Restaurer l’original", "Ripristina originale", "Original wiederherstellen"},
      {"delete", "Delete", "Eliminar", "Supprimer", "Elimina", "Löschen"},
      {"cancel", "Cancel", "Cancelar", "Annuler", "Annulla", "Abbrechen"},
      {"delete_folder_body", "This deletes only the virtual folder and preserves its custom image. Installed games and their data will not be deleted.", "Esto elimina solo la carpeta virtual y conserva su imagen personalizada. No se eliminarán los juegos instalados ni sus datos.", "Seul le dossier virtuel sera supprimé et son image personnalisée conservée. Les jeux installés et leurs données ne seront pas supprimés.", "Verrà eliminata solo la cartella virtuale e l’immagine personalizzata sarà conservata. I giochi installati e i relativi dati non verranno eliminati.", "Nur der virtuelle Ordner wird gelöscht; sein benutzerdefiniertes Bild bleibt erhalten. Installierte Spiele und ihre Daten werden nicht gelöscht."},
      {"save_changes", "Save Changes", "Guardar cambios", "Enregistrer", "Salva modifiche", "Änderungen speichern"},
      {"edit_games", "Edit Games", "Editar juegos", "Modifier les jeux", "Modifica giochi", "Spiele bearbeiten"},
      {"edit_game", "Edit Game", "Editar juego", "Modifier le jeu", "Modifica gioco", "Spiel bearbeiten"},
      {"rename_game", "Rename Game", "Renombrar juego", "Renommer le jeu", "Rinomina gioco", "Spiel umbenennen"},
      {"restore_game", "Restore Game", "Restaurar juego", "Restaurer le jeu", "Ripristina gioco", "Spiel wiederherstellen"},
      {"move_up", "Move Up", "Mover arriba", "Monter", "Sposta su", "Nach oben"},
      {"move_down", "Move Down", "Mover abajo", "Descendre", "Sposta giù", "Nach unten"},
      {"position", "Position", "Posición", "Position", "Posizione", "Position"},
      {"no_folder_selected", "No folder is selected for editing.", "No hay ninguna carpeta seleccionada.", "Aucun dossier n’est sélectionné.", "Nessuna cartella selezionata.", "Kein Ordner ausgewählt."},
      {"no_game_selected", "No game is selected.", "No hay ningún juego seleccionado.", "Aucun jeu n’est sélectionné.", "Nessun gioco selezionato.", "Kein Spiel ausgewählt."},
      {"game_missing", "The selected game is no longer in this folder.", "El juego seleccionado ya no está en esta carpeta.", "Le jeu sélectionné ne se trouve plus dans ce dossier.", "Il gioco selezionato non è più in questa cartella.", "Das ausgewählte Spiel befindet sich nicht mehr in diesem Ordner."},
      {"image_source_hint", "Choose a PNG from USB or internal storage.", "Elige un PNG del USB o del almacenamiento interno.", "Choisissez un PNG sur USB ou dans le stockage interne.", "Scegli un PNG da USB o dalla memoria interna.", "Wähle ein PNG von USB oder aus dem internen Speicher."},
      {"manage_games_hint", "Manage, rename and reorder games.", "Gestiona, renombra y ordena los juegos.", "Gérez, renommez et réorganisez les jeux.", "Gestisci, rinomina e riordina i giochi.", "Spiele verwalten, umbenennen und sortieren."},
      {"save_changes_hint", "Save the current folder game list.", "Guarda la lista actual de juegos de la carpeta.", "Enregistrez la liste actuelle des jeux du dossier.", "Salva l’elenco attuale dei giochi della cartella.", "Speichere die aktuelle Spieleliste des Ordners."},
      {"rename_game_hint", "Set a custom game name.", "Establece un nombre personalizado.", "Définissez un nom personnalisé.", "Imposta un nome personalizzato.", "Lege einen benutzerdefinierten Namen fest."},
      {"restore_game_hint", "Restore original name and preserve custom image.", "Restaura el nombre original y conserva la imagen personalizada.", "Restaure le nom d’origine et conservez l’image personnalisée.", "Ripristina il nome originale e conserva l’immagine personalizzata.", "Stelle den Originalnamen wieder her und behalte das benutzerdefinierte Bild."},
      {"move_up_hint", "Move this game one position up.", "Sube este juego una posición.", "Déplacez ce jeu d’une position vers le haut.", "Sposta questo gioco di una posizione in alto.", "Verschiebe dieses Spiel eine Position nach oben."},
      {"move_down_hint", "Move this game one position down.", "Baja este juego una posición.", "Déplacez ce jeu d’une position vers le bas.", "Sposta questo gioco di una posizione in basso.", "Verschiebe dieses Spiel eine Position nach unten."},
      {"remove_from_folder_hint", "Remove this game from the current folder.", "Quita este juego de la carpeta actual.", "Retirez ce jeu du dossier actuel.", "Rimuovi questo gioco dalla cartella attuale.", "Entferne dieses Spiel aus dem aktuellen Ordner."},
      {"game", "game", "juego", "jeu", "gioco", "Spiel"},
      {"games", "games", "juegos", "jeux", "giochi", "Spiele"},
      {"internal", "Internal", "Interno", "Interne", "Interno", "Intern"},
      {"external", "External", "Externo", "Externe", "Esterno", "Extern"},
      {"png_images", "PNG images", "Imágenes PNG", "Images PNG", "Immagini PNG", "PNG-Bilder"},
      {"new", "New", "Nuevo", "Nouveau", "Nuovo", "Neu"},
      {"edit_folder", "Edit Folder", "Editar carpeta", "Modifier le dossier", "Modifica cartella", "Ordner bearbeiten"},
      {"folder_label", "Folder", "Carpeta", "Dossier", "Cartella", "Ordner"},
      {"choose_game_again", "Select the game again from Add to Folder in its Options menu.", "Vuelve a seleccionar el juego desde Añadir a carpeta en su menú Opciones.", "Sélectionnez à nouveau le jeu via Ajouter au dossier dans son menu Options.", "Seleziona di nuovo il gioco da Aggiungi alla cartella nel menu Opzioni.", "Wähle das Spiel erneut über Zu Ordner hinzufügen im Optionsmenü."},
  };
  static const int column = [] {
    int language = 1;
    if (sceSystemServiceParamGetInt(1, &language) != 0)
      language = 1;
    switch (language) {
    case 3: case 20: return 1; // Spanish, including Latin America
    case 2: case 22: return 2; // French, including Canada
    case 5: return 3; // Italian
    case 4: return 4; // German
    case 18: return 0; // English UK
    default: return 0; // English fallback
    }
  }();
  for (const Translation &entry : catalogue) {
    if (strcmp(entry.key, key) != 0)
      continue;
    const char *values[] = {entry.en, entry.es, entry.fr, entry.it, entry.de};
    return values[column];
  }
  return key ? key : "";
}

bool valid_title(const std::string &id) {
  if (id.size() != 9 || id == "NPXS40071" || id == "NPXS40139")
    return false;

  for (char c : id)
    if (!isalnum((unsigned char)c))
      return false;

  return true;
}

constexpr char kPfmRoot[] = DATA_DIR "PS5 Folder Manager/";
constexpr char kPfmGames[] = DATA_DIR "PS5 Folder Manager/games/";
constexpr char kPfmFolders[] = DATA_DIR "PS5 Folder Manager/folders/";
constexpr char kPfmImages[] = DATA_DIR "PS5 Folder Manager/images/";

std::map<std::string, std::string> game_icons;
std::string icon_files_state;
unsigned icons_version = 0;
bool icons_initialized = false;

std::string icon_files_fingerprint() {
  std::string result;
  for (const std::string &dir : {kPfmGames, kPfmFolders}) {
    std::vector<std::string> names;
    if (!list_dir(dir, names)) continue;
    std::sort(names.begin(), names.end());
    for (const auto &name : names) {
      if (name.size() < 4 || name.compare(name.size()-4, 4, ".png"))
        continue;
      std::string path = dir + name;
      struct stat st {};
      if (stat(path.c_str(), &st) || !S_ISREG(st.st_mode)) continue;
      result += path + "|" + std::to_string((long long)st.st_size) + "|" +
                std::to_string((long long)st.st_mtim.tv_sec) + "|" +
                std::to_string((long long)st.st_mtim.tv_nsec) + "|" +
                std::to_string((long long)st.st_ctim.tv_sec) + "|" +
                std::to_string((long long)st.st_ctim.tv_nsec) + "|" +
                std::to_string((long long)st.st_ino) + "\n";
    }
  }
  return result;
}

void refresh_game_icons() {
  mkdir(kPfmRoot, 0777); chmod(kPfmRoot, 0777);
  mkdir(kPfmGames, 0777); chmod(kPfmGames, 0777);
  mkdir(kPfmFolders, 0777); chmod(kPfmFolders, 0777);
  mkdir(kPfmImages, 0777); chmod(kPfmImages, 0777);

  std::string fingerprint = icon_files_fingerprint();
  if (icons_initialized && fingerprint == icon_files_state) return;

  icon_files_state = fingerprint;
  game_icons.clear();
  std::vector<std::string> names;

  if (list_dir(kPfmGames, names)) {
    std::sort(names.begin(), names.end());
    for (const auto &name : names) {
      if (name.size() != 13 || name.compare(9, 4, ".png")) continue;
      std::string title = name.substr(0, 9);
      if (!valid_title(title)) continue;
      std::string path = std::string(kPfmGames) + name;
      struct stat st {};
      if (stat(path.c_str(), &st) || !S_ISREG(st.st_mode)) continue;
      if (!valid_png(path)) {
        hen_log(WARN, "[Folders] Invalid game icon: %s", path.c_str());
        continue;
      }
      game_icons[title] = path;
    }
  }

  if (++icons_version == 0) icons_version = 1;
  icons_initialized = true;
  hen_log(INFO, "[Folders] Icon catalog v%u: %lu game icons",
          icons_version, (unsigned long)game_icons.size());
}

json game_icons_json() {
  json result = json::object();
  for (const auto &entry : game_icons)
    result[entry.first] =
        entry.second + "?ts=" + std::to_string(icons_version);
  return result;
}

std::string describe_folders(const std::vector<Folder> &folders) {
  std::string text = std::to_string(folders.size()) + " folder(s)";

  for (const Folder &folder : folders)
    text +=
        " " + folder.name + "[" + std::to_string(folder.titles.size()) + "]";

  return text;
}

std::vector<Folder> load_folders() {
  std::vector<Folder> folders;
  std::string text = read_text_file(HOME_FOLDERS_FILE);
  size_t skipped = 0;

  if (text.empty())
    return folders;

  json root = json::parse(text, nullptr, false);

  if (root.is_discarded() || !root.is_object() || !root.contains("folders") ||
      !root["folders"].is_array()) {
    hen_log(WARN, "[Folders] %s is not a folder list, ignoring it",
            HOME_FOLDERS_FILE);
    return folders;
  }

  for (const json &entry : root["folders"]) {
    if (!entry.is_object() || folders.size() >= kMaxFolders) {
      skipped++;
      continue;
    }

    Folder folder;

    if (entry.contains("name") && entry["name"].is_string())
      folder.name = entry["name"].get<std::string>();

    if (entry.contains("titles") && entry["titles"].is_array())
      for (const json &title : entry["titles"])
        if (title.is_string() && folder.titles.size() < kMaxTitles &&
            valid_title(title.get<std::string>()))
          folder.titles.push_back(title.get<std::string>());

    if (!folder.name.empty())
      folders.push_back(folder);
    else
      skipped++;
  }

  if (skipped)
    hen_log(WARN,
            "[Folders] Skipped %lu entry(ies) in %s: no name, no valid title "
            "or past the limit of %lu folders",
            (unsigned long)skipped, HOME_FOLDERS_FILE,
            (unsigned long)kMaxFolders);

  return folders;
}

json folders_json(const std::vector<Folder> &folders, bool icons = false) {
  json list = json::array();
  std::vector<std::string> kept;

  for (const Folder &folder : folders) {
    std::string icon = icons ? folder_icon(folder.titles, folder.name) : "";

    if (!icon.empty()) {
      kept.push_back(icon);
      icon += "?ts=" + std::to_string(folders_version);
    }

    list.push_back(
        {{"name", folder.name}, {"titles", folder.titles}, {"icon", icon}});
  }

  if (icons)
    folder_icons_prune(kept);

  return list;
}

bool save_folders(const std::vector<Folder> &folders) {
  std::string text = json{{"folders", folders_json(folders)}}.dump(2) + "\n";
  std::string temp = std::string(HOME_FOLDERS_FILE) + ".tmp";
  FILE *file = fopen(temp.c_str(), "wb");

  if (!file) {
    hen_log(ERROR, "[Folders] Could not create %s: %s", temp.c_str(),
            sce_error(errno).c_str());
    return false;
  }

  bool written = fwrite(text.data(), 1, text.size(), file) == text.size();

  written = fclose(file) == 0 && written;

  if (!written || rename(temp.c_str(), HOME_FOLDERS_FILE) != 0) {
    hen_log(ERROR, "[Folders] Could not %s %s: %s",
            written ? "move the new list to" : "write", HOME_FOLDERS_FILE,
            sce_error(errno).c_str());
    remove(temp.c_str());
    return false;
  }

  hen_log(DEBUG, "[Folders] Saved %s", describe_folders(folders).c_str());

  return true;
}

int folder_of(const std::vector<Folder> &folders, const std::string &title) {
  for (size_t i = 0; i < folders.size(); i++)
    for (const std::string &member : folders[i].titles)
      if (member == title)
        return (int)i;

  return -1;
}

void remove_title(std::vector<Folder> &folders, const std::string &title) {
  for (Folder &folder : folders)
    std::erase(folder.titles, title);
}

std::string next_name(const std::vector<Folder> &folders) {
  for (int n = 1;; n++) {
    std::string name = "Carpeta" + std::to_string(n);
    std::string safe = folder_custom_name(name);
    bool used = false;

    for (const Folder &folder : folders) {
      used = used || folder.name == name;
      if (!safe.empty())
        used = used || folder_custom_name(folder.name) == safe;
    }

    if (!used)
      return name;
  }
}

void folders_changed() {
  folders_version++;

  if (!home_folders_active()) {
    hen_log(INFO,
            "[Folders] Now at version %u; the home screen is not patched, "
            "reloading it",
            folders_version);
    queue_app_reload(HOMEUI_TITLE_ID);
    return;
  }

  hen_log(DEBUG, "[Folders] Now at version %u, waiting for the apps to sync",
          folders_version);

  sync_pending = true;
  sync_deadline = std::chrono::steady_clock::now() + kSyncWindow;
}

static bool title_installed(const std::string &title) {
  static std::set<std::string> had_meta;
  struct stat info;

  for (const char *dir : {"/user/appmeta/", "/user/appmeta/external/"})
    if (stat((dir + title).c_str(), &info) == 0) {
      had_meta.insert(title);
      return true;
    }

  if (had_meta.count(title))
    return false;

  for (const char *dir :
       {"/user/app/", "/mnt/ext0/user/app/", "/mnt/ext1/user/app/"})
    if (stat((dir + title).c_str(), &info) == 0)
      return true;

  return false;
}

static bool save_folders_pruning_empty(std::vector<Folder> &folders);

static void drop_uninstalled(bool sync) {
  std::vector<Folder> folders = load_folders();
  bool changed = false;

  for (Folder &folder : folders)
    std::erase_if(folder.titles, [&](const std::string &title) {
      if (title_installed(title))
        return false;

      hen_log(INFO, "[Folders] %s is no longer installed, taking it out of %s",
              title.c_str(), folder.name.c_str());
      changed = true;

      return true;
    });

  if (!changed)
    return;


  if (!save_folders_pruning_empty(folders))
    return;

  if (sync)
    folders_changed();
  else
    folders_version++;
}

std::string query_value(const std::string &uri, const std::string &key) {
  for (size_t at = uri.find(key + "="); at != std::string::npos;
       at = uri.find(key + "=", at + 1)) {
    if (at && uri[at - 1] != '&' && uri[at - 1] != '?')
      continue;

    size_t start = at + key.size() + 1;

    return uri.substr(start, uri.find('&', start) - start);
  }

  return {};
}


// Guarda los cambios eliminando carpetas vacías y preservando sus iconos.
// Las copias se completan y verifican antes de modificar el JSON.
static bool save_folders_pruning_empty(std::vector<Folder> &folders) {
  struct PreservedIcon {
    std::string source;
    std::string destination;
    dev_t device;
    ino_t inode;
  };

  std::vector<PreservedIcon> preserved;
  std::vector<Folder> kept;
  constexpr size_t kMaxIconBytes = 64 * 1024 * 1024;

  for (const Folder &folder : folders) {
    if (!folder.titles.empty()) {
      kept.push_back(folder);
      continue;
    }

    const std::string safe = folder_custom_name(folder.name);
    if (safe.empty()) {
      hen_log(ERROR, "[Folders] Cannot preserve icon of empty folder");
      goto rollback;
    }

    {
      const std::string source =
          std::string(kPfmFolders) + safe + ".png";
      struct stat st {};

      if (lstat(source.c_str(), &st) != 0) {
        if (errno == ENOENT)
          continue;

        hen_log(ERROR, "[Folders] Cannot inspect %s: %s",
                source.c_str(), sce_error(errno).c_str());
        goto rollback;
      }

      if (!S_ISREG(st.st_mode) || st.st_size <= 0 ||
          (uint64_t)st.st_size > kMaxIconBytes || !valid_png(source)) {
        hen_log(ERROR, "[Folders] Refusing to discard invalid icon %s",
                source.c_str());
        goto rollback;
      }

      int input = open(source.c_str(), O_RDONLY);
      if (input < 0) {
        hen_log(ERROR, "[Folders] Cannot open %s: %s",
                source.c_str(), sce_error(errno).c_str());
        goto rollback;
      }

      struct stat opened {};
      bool ok = fstat(input, &opened) == 0 &&
                S_ISREG(opened.st_mode) &&
                opened.st_dev == st.st_dev &&
                opened.st_ino == st.st_ino &&
                opened.st_size == st.st_size;

      std::vector<uint8_t> bytes;
      if (ok) {
        bytes.resize((size_t)opened.st_size);
        ok = read_all(input, bytes.data(), bytes.size()) == bytes.size();
      }
      if (close(input) != 0)
        ok = false;

      if (!ok) {
        hen_log(ERROR, "[Folders] Incomplete icon read: %s",
                source.c_str());
        goto rollback;
      }

      if ((mkdir(kPfmRoot, 0777) != 0 && errno != EEXIST) ||
          (mkdir(kPfmImages, 0777) != 0 && errno != EEXIST)) {
        hen_log(ERROR, "[Folders] Cannot prepare images/: %s",
                sce_error(errno).c_str());
        goto rollback;
      }

      chmod(kPfmRoot, 0777);
      chmod(kPfmImages, 0777);

      std::string destination;
      int output = -1;

      for (unsigned n = 0; n <= 9999; ++n) {
        const std::string filename =
            safe + (n ? "_" + std::to_string(n) : "") + ".png";
        const std::string candidate = std::string(kPfmImages) + filename;

        output = open(candidate.c_str(),
                      O_WRONLY | O_CREAT | O_EXCL, 0644);
        if (output >= 0) {
          destination = candidate;
          break;
        }
        if (errno != EEXIST) {
          hen_log(ERROR, "[Folders] Cannot reserve %s: %s",
                  candidate.c_str(), sce_error(errno).c_str());
          goto rollback;
        }
      }

      if (output < 0) {
        hen_log(ERROR, "[Folders] No free filename in images/");
        goto rollback;
      }

      bool write_ok = write_all(output, bytes.data(), bytes.size());
      if (write_ok)
        write_ok = fsync(output) == 0;
      if (close(output) != 0)
        write_ok = false;

      if (!write_ok || !valid_png(destination)) {
        unlink(destination.c_str());
        hen_log(ERROR, "[Folders] Icon copy verification failed");
        goto rollback;
      }

      struct stat check {};
      if (lstat(source.c_str(), &check) != 0 ||
          check.st_dev != st.st_dev || check.st_ino != st.st_ino) {
        unlink(destination.c_str());
        hen_log(ERROR, "[Folders] Original icon changed during copy");
        goto rollback;
      }

      preserved.push_back(
          {source, destination, st.st_dev, st.st_ino});
    }
  }

  if (!save_folders(kept)) {
    hen_log(ERROR, "[Folders] JSON save failed; preserving original folders");
    goto rollback;
  }

  folders = std::move(kept);

  // El JSON ya está guardado. Retirar únicamente los originales
  // que siguen siendo exactamente los archivos que copiamos.
  for (const PreservedIcon &icon : preserved) {
    struct stat check {};
    if (lstat(icon.source.c_str(), &check) == 0 &&
        S_ISREG(check.st_mode) &&
        check.st_dev == icon.device &&
        check.st_ino == icon.inode) {
      if (unlink(icon.source.c_str()) != 0)
        hen_log(WARN, "[Folders] Preserved icon remains in folders/: %s",
                icon.source.c_str());
    } else {
      hen_log(WARN, "[Folders] Original icon changed; copy retained in images/");
    }
  }

  for (const PreservedIcon &icon : preserved)
    hen_log(INFO, "[Folders] Preserved icon in images/: %s",
            icon.destination.c_str());

  return true;

rollback:
  for (const PreservedIcon &icon : preserved)
    unlink(icon.destination.c_str());
  return false;
}

std::string clean_folder_name(const std::string &text) {
  std::string name;

  for (unsigned char c : text)
    if (c >= 0x20 && c != 0x7f && c != '\'')
      name += (char)c;

  size_t first = name.find_first_not_of(' ');

  if (first == std::string::npos)
    return {};

  name = name.substr(first, name.find_last_not_of(' ') - first + 1);

  if (name.size() > kMaxNameBytes) {
    name.resize(kMaxNameBytes);

    while (!name.empty() && ((unsigned char)name.back() & 0xC0) == 0x80)
      name.pop_back();

    if (!name.empty() && (unsigned char)name.back() >= 0xC0)
      name.pop_back();
  }

  return name;
}

void rename_folder(size_t index, const std::string &text) {
  std::string name = clean_folder_name(text);

  if (name.empty()) {
    hen_log(WARN, "[Folders] Rename ignored, the new name is empty");
    return;
  }

  std::lock_guard<std::mutex> guard(folders_lock);
  std::vector<Folder> folders = load_folders();

  if (index >= folders.size() || folders[index].name == name) {
    hen_log(INFO, "[Folders] Rename of folder %lu of %lu to %s changes nothing",
            (unsigned long)index, (unsigned long)folders.size(), name.c_str());
    return;
  }

  for (size_t i = 0; i < folders.size(); i++) {
    if (i == index)
      continue;

    if (folders[i].name == name) {
      hen_log(WARN, "[Folders] Rename ignored, %s is already a folder",
              name.c_str());
      return;
    }

    const std::string new_safe = folder_custom_name(name);
    if (!new_safe.empty() &&
        folder_custom_name(folders[i].name) == new_safe) {
      hen_log(WARN,
              "[Folders] Rename ignored: normalized name %s is already used "
              "by folder %s",
              new_safe.c_str(), folders[i].name.c_str());
      return;
    }
  }

  const std::string old_name = folders[index].name;
  const std::string old_safe = folder_custom_name(old_name);
  const std::string new_safe = folder_custom_name(name);
  const std::string icon_dir = DATA_DIR "PS5 Folder Manager/folders/";

  std::string old_icon;
  std::string new_icon;
  bool migrate_icon = false;

  if (!old_safe.empty() && old_safe != new_safe) {
    old_icon = icon_dir + old_safe + ".png";

    struct stat old_info {};
    if (lstat(old_icon.c_str(), &old_info) == 0) {
      if (!S_ISREG(old_info.st_mode)) {
        hen_log(WARN, "[Folders] Cannot migrate non-regular icon %s",
                old_icon.c_str());
        return;
      }

      if (new_safe.empty()) {
        hen_log(WARN,
                "[Folders] Rename would detach the custom folder icon");
        return;
      }

      for (size_t i = 0; i < folders.size(); i++) {
        if (i != index &&
            folder_custom_name(folders[i].name) == new_safe) {
          hen_log(WARN,
                  "[Folders] Icon migration blocked: normalized name %s "
                  "is already used by folder %s",
                  new_safe.c_str(), folders[i].name.c_str());
          return;
        }
      }

      new_icon = icon_dir + new_safe + ".png";
      struct stat new_info {};

      if (lstat(new_icon.c_str(), &new_info) == 0) {
        hen_log(WARN, "[Folders] Icon destination already exists: %s",
                new_icon.c_str());
        return;
      }

      if (errno != ENOENT) {
        hen_log(ERROR, "[Folders] Cannot inspect icon destination %s: %s",
                new_icon.c_str(), sce_error(errno).c_str());
        return;
      }

      migrate_icon = true;
    } else if (errno != ENOENT) {
      hen_log(ERROR, "[Folders] Cannot inspect icon %s: %s",
              old_icon.c_str(), sce_error(errno).c_str());
      return;
    }
  }

  hen_log(INFO, "[Folders] Renaming %s to %s",
          old_name.c_str(), name.c_str());

  if (migrate_icon && rename(old_icon.c_str(), new_icon.c_str()) != 0) {
    hen_log(ERROR, "[Folders] Could not migrate icon %s: %s",
            old_icon.c_str(), sce_error(errno).c_str());
    return;
  }

  folders[index].name = name;

  if (!save_folders(folders)) {
    if (migrate_icon && rename(new_icon.c_str(), old_icon.c_str()) != 0)
      hen_log(ERROR,
              "[Folders] CRITICAL: Could not roll back icon migration %s -> %s",
              new_icon.c_str(), old_icon.c_str());

    hen_log(ERROR, "[Folders] Could not write %s", HOME_FOLDERS_FILE);
    return;
  }

  if (draft.active && draft.edit && draft.folder == old_name)
    draft.folder = name;

  folders_changed();
}
void create_new_folder(const std::string &text) {
  std::lock_guard<std::mutex> guard(folders_lock);
  std::string title = new_folder_title;

  if (title.empty())
    return;

  std::vector<Folder> folders = load_folders();
  std::string name = clean_folder_name(text);

  remove_title(folders, title);

  if (folders.size() >= kMaxFolders) {
    new_folder_title.clear();
    pick_title = title;
    pick_time = std::chrono::steady_clock::now();
    hen_log(WARN,
            "[Folders] No room for a new folder for %s; restored pending game",
            title.c_str());
    return;
  }

  const std::string requested_safe = folder_custom_name(name);
  for (const Folder &folder : folders) {
    if (folder.name == name ||
        (!requested_safe.empty() &&
         folder_custom_name(folder.name) == requested_safe)) {
      hen_log(WARN,
              "[Folders] %s conflicts with an existing folder name; "
              "using a free name",
              name.c_str());
      name.clear();
      break;
    }
  }

  if (name.empty())
    name = next_name(folders);

  folders.push_back({name, {title}});

  if (!save_folders_pruning_empty(folders)) {
    new_folder_title.clear();
    pick_title = title;
    pick_time = std::chrono::steady_clock::now();
    hen_log(ERROR,
            "[Folders] Could not write %s; restored pending game %s",
            HOME_FOLDERS_FILE, title.c_str());
    return;
  }

  new_folder_title.clear();
  hen_log(INFO, "[Folders] %s added to new folder %s", title.c_str(),
          name.c_str());
  folders_changed();
}

void run_folder_sync_fallback() {
  bool reload = false;

  {
    std::lock_guard<std::mutex> guard(folders_lock);

    if (sync_pending && std::chrono::steady_clock::now() > sync_deadline) {
      sync_pending = false;
      reload = true;
    }
  }

  if (!reload)
    return;

  hen_log(WARN,
          "[Folders] The home screen did not pick up the change, reloading "
          "it");
  queue_app_reload(HOMEUI_TITLE_ID);
}

void run_page_closing() {
  if (close_pages <= 0)
    return;

  if (close_wait > 0) {
    close_wait--;
    return;
  }

  close_pages--;
  close_wait = kPageCloseFrames;

  if (!close_settings_page()) {
    close_pages = 0;
    go_home = true;
  }
}

void finish_search(const std::string &text, bool accepted) {
  std::lock_guard<std::mutex> guard(search_lock);

  search_result = text;
  search_state = accepted ? 1 : 0;
}

void *leave_folder_thread(void *) {
  launch_by_uri("pshomeui:navigateToHome?bootCondition=psButton");

  return nullptr;
}

void run_go_home() {
  if (leave_folder) {
    leave_folder = false;
    hen_log(INFO, "[Folders] The open folder emptied, going home");

    pthread_t thread;
    int result = pthread_create(&thread, nullptr, leave_folder_thread, nullptr);

    if (!result)
      pthread_detach(thread);
    else
      hen_log(WARN, "[Folders] Could not start the go-home thread: %s",
              sce_error(result).c_str());
  }

  if (!go_home || !boot_available())
    return;

  go_home = false;

  MonoRoot home(
      reinterpret_cast<MonoObject *>(mono_string_new(Root_Domain, kHomeUri)));
  MonoRoot none(
      reinterpret_cast<MonoObject *>(mono_string_new(Root_Domain, "")));

  if (home.get() && none.get())
    boot_uri(reinterpret_cast<MonoString *>(home.get()), 0,
             reinterpret_cast<MonoString *>(none.get()));
}
}

std::string folder_text(const char *key) { return folder_text_impl(key); }

std::vector<FolderOption> folder_options(const std::string &title) {
  std::vector<FolderOption> options;

  if (!valid_title(title))
    return options;

  std::lock_guard<std::mutex> guard(folders_lock);
  std::vector<Folder> folders = load_folders();
  int current = folder_of(folders, title);
  std::string prefix = kUriPrefix;
  std::string suffix = "&titleid=" + title;

  if (current >= 0) {
    hen_log(DEBUG, "[Folders] Options for %s: it is in %s, offering Remove",
            title.c_str(), folders[current].name.c_str());
    options.push_back({"MENU_ID_FOLDER_REMOVE",
                       "★ " + folder_text("remove_from_folder") + " " + folders[current].name,
                       prefix + "Remove" + suffix});
    return options;
  }

  hen_log(DEBUG, "[Folders] Options for %s: in no folder, offering Add (%s)",
          title.c_str(), describe_folders(folders).c_str());
  options.push_back(
      {"MENU_ID_FOLDER_PICK", "★ " + folder_text("add_folder"), prefix + "Pick" + suffix});

  return options;
}

void folder_edit_rename() {
  FolderDraftView current = folder_draft();

  if (!current.active || !current.edit || current.folder.empty()) {
    hen_log(WARN, "[Folders] No folder is active for editing");
    return;
  }

  const std::string original = current.folder;

  request_keyboard(
      "Rename Folder", original, kMaxNameBytes, 0, true,
      [original](bool accepted, const std::string &text) {
        if (!accepted)
          return;

        std::vector<FolderSummary> folders = folder_list();

        for (size_t i = 0; i < folders.size(); i++) {
          if (folders[i].name == original) {
            rename_folder(i, text);
            return;
          }
        }

        hen_log(WARN, "[Folders] Folder %s no longer exists",
                original.c_str());
      });
}

FolderUri handle_folder_uri(const std::string &uri) {
  size_t at = uri.find(kUriPrefix);

  if (at == std::string::npos)
    return FolderUri::NotOurs;

  std::string action = uri.substr(at + sizeof(kUriPrefix) - 1);
  std::string title = query_value(uri, "titleid");

  if (!valid_title(title)) {
    hen_log(WARN, "[Folders] Ignoring %s: no title id", uri.c_str());
    return FolderUri::Done;
  }

  // Virtual folder tiles use a stable synthetic NEXFnnnnn title while
  // their menu is being built. Resolve it against the current persisted list.
  if (title.starts_with("NEXF") &&
      std::all_of(title.begin() + 4, title.end(),
                  [](unsigned char c) { return std::isdigit(c); })) {
    const std::vector<FolderSummary> summaries = folder_list();
    const int slot = std::atoi(title.c_str() + 4) - 1;
    if (slot < 0 || (size_t)slot >= summaries.size())
      return FolderUri::Done;

    const std::string folder_name = summaries[slot].name;
    if (action.starts_with("Order"))
      return FolderUri::OpenOrder;

    if (action.starts_with("Image"))
      return folder_image_begin_folder(folder_name) ? FolderUri::OpenImage
                                                     : FolderUri::Done;

    if (action.starts_with("Rename")) {
      request_keyboard(
          "Rename Folder", folder_name, kMaxNameBytes, 0, true,
          [folder_name](bool accepted, const std::string &text) {
            if (!accepted)
              return;
            const std::vector<FolderSummary> current = folder_list();
            for (size_t i = 0; i < current.size(); ++i)
              if (current[i].name == folder_name) {
                rename_folder(i, text);
                return;
              }
          });
      return FolderUri::OpenRename;
    }

    if (action.starts_with("Delete")) {
      std::lock_guard<std::mutex> guard(folders_lock);
      std::vector<Folder> folders = load_folders();
      auto found = std::find_if(
          folders.begin(), folders.end(),
          [&](const Folder &folder) { return folder.name == folder_name; });
      if (found == folders.end())
        return FolderUri::Done;

      const int index = (int)std::distance(folders.begin(), found);
      draft = FolderDraftView{};
      draft.active = true;
      draft.edit = true;
      draft.slot = index;
      draft.folder = found->name;
      draft.titles = found->titles;
      return FolderUri::OpenDelete;
    }
  }

  // Start the game picker before taking folders_lock: its validator reads the
  // persisted folder list under that same mutex.
  if (action.starts_with("Image"))
    return folder_image_begin_game(title) ? FolderUri::OpenImage
                                          : FolderUri::Done;

  std::lock_guard<std::mutex> guard(folders_lock);
  std::vector<Folder> folders = load_folders();
  std::string result;
  bool emptied = false;

  hen_log(DEBUG, "[Folders] Action %s with %s", uri.c_str() + at,
          describe_folders(folders).c_str());

  if (action.starts_with("Pick")) {
    pick_title = title;
    pick_time = std::chrono::steady_clock::now();

    return FolderUri::OpenPick;
  }

  if (action.starts_with("Edit")) {
    int index = folder_of(folders, title);

    if (index < 0) {
      hen_log(WARN, "[Folders] No folder holds %s to edit", title.c_str());
      return FolderUri::Done;
    }

    draft = FolderDraftView{};
    draft.active = true;
    draft.edit = true;
    draft.slot = index;
    draft.folder = folders[index].name;
    draft.titles = folders[index].titles;

    return FolderUri::OpenEdit;
  }

  if (action.starts_with("Rename")) {
    int index = folder_of(folders, title);

    if (index < 0) {
      hen_log(WARN, "[Folders] No folder holds %s to rename", title.c_str());
      return FolderUri::Done;
    }

    new_folder_title.clear();
    request_keyboard("Rename Folder", folders[index].name, kMaxNameBytes, 0,
                     true, [index](bool accepted, const std::string &text) {
                       if (accepted)
                         rename_folder(index, text);
                     });

    return FolderUri::OpenRename;
  }

  if (action.starts_with("Delete")) {
    int index = folder_of(folders, title);

    if (index < 0) {
      hen_log(WARN, "[Folders] No folder holds %s to delete", title.c_str());
      return FolderUri::Done;
    }

    draft = FolderDraftView{};
    draft.active = true;
    draft.edit = true;
    draft.slot = index;
    draft.folder = folders[index].name;
    draft.titles = folders[index].titles;

    return FolderUri::OpenEdit;
  } else if (action.starts_with("New")) {
    remove_title(folders, title);

    if (folders.size() < kMaxFolders) {
      folders.push_back({next_name(folders), {title}});
      result = "added to new " + folders.back().name;
    } else {
      pick_title = title;
      pick_time = std::chrono::steady_clock::now();
      hen_log(WARN,
              "[Folders] Folder limit reached; restored pending game %s",
              title.c_str());
    }
  } else if (action.starts_with("Remove")) {
    int index = folder_of(folders, title);

    if (index < 0) {
      hen_log(WARN, "[Folders] No folder holds %s to remove", title.c_str());
      return FolderUri::Done;
    }

    emptied = folders[index].titles.size() <= 1;
    remove_title(folders, title);
    result = "removed from its folder";
  }

  if (result.empty()) {
    hen_log(WARN, "[Folders] Nothing to do for %s", uri.c_str());
    return FolderUri::Done;
  }

  if (!save_folders_pruning_empty(folders)) {
    if (action.starts_with("New")) {
      pick_title = title;
      pick_time = std::chrono::steady_clock::now();
      hen_log(ERROR,
              "[Folders] Could not write %s; restored pending game %s",
              HOME_FOLDERS_FILE, title.c_str());
    } else {
      hen_log(ERROR, "[Folders] Could not write %s", HOME_FOLDERS_FILE);
    }
    return FolderUri::Done;
  }

  hen_log(INFO, "[Folders] %s %s", title.c_str(), result.c_str());
  folders_changed();

  if (emptied) {
    leave_folder = true;
  }

  return FolderUri::Done;
}

static std::string home_running_data(std::string *title_out = nullptr,
                                     bool *media_out = nullptr) {
  std::string running = is_app_running() ? app_tid() : "";
  static std::string cached_title;
  static bool cached_media = false;

  if (running != cached_title) {
    cached_title = running;
    cached_media = false;

    if (!running.empty()) {
      for (const char *base :
           {"/system_data/priv/appmeta/", "/user/appmeta/",
            "/system_data/priv/appmeta/external/", "/user/appmeta/external/"}) {
        std::string metadata =
            read_text_file(std::string(base) + running + "/param.json");

        if (metadata.empty())
          continue;

        json app = json::parse(metadata, nullptr, false);

        if (!app.is_discarded() && app.contains("applicationCategoryType") &&
            app["applicationCategoryType"].is_number())
          cached_media = app["applicationCategoryType"].get<int>() > 0;

        break;
      }
    }
  }

  if (title_out)
    *title_out = running;
  if (media_out)
    *media_out = cached_media;

  return std::string(kScriptGlobal) +
         ".__nexhenRunningTitle = " + json(running).dump() + ";\n" +
         std::string(kScriptGlobal) +
         ".__nexhenRunningMedia = " + (cached_media ? "true" : "false") +
         ";\n" + std::string(kScriptGlobal) +
         ".__nexhenTitleIds = " + (show_title_ids.load() ? "true" : "false") +
         ";\n" + std::string(kScriptGlobal) +
         ".__nexhenHidePsn = " + (hide_psn_tiles.load() ? "true" : "false") +
         ";\n";
}

static std::mutex versions_lock;
static std::string versions_text = "{}";
static std::atomic<unsigned> versions_generation{0};
static std::atomic<bool> versions_busy{false};

static void load_title_versions() {
  std::string blob;

  if (ipc_send(LIST, {(int32_t)LIST_VERSIONS}, &blob)) {
    json versions = json::parse(blob, nullptr, false);

    if (versions.is_object()) {
      std::string text = versions.dump(-1, ' ', true);
      std::lock_guard<std::mutex> guard(versions_lock);

      if (text != versions_text) {
        versions_text = text;
        versions_generation++;
        hen_log(DEBUG, "[Folders] Got the app version of %lu title(s)",
                (unsigned long)versions.size());
      }
    }
  } else {
    hen_log(WARN, "[Folders] The daemon gave no app versions");
  }
}

static void *title_versions_thread(void *) {
  load_title_versions();
  versions_busy = false;

  return nullptr;
}

static void refresh_title_versions() {
  if (!show_title_ids.load() || versions_busy.exchange(true))
    return;

  pthread_t thread;
  int result = pthread_create(&thread, nullptr, title_versions_thread, nullptr);

  if (result) {
    hen_log(WARN, "[Folders] Could not start the app version thread: %s",
            sce_error(result).c_str());
    versions_busy = false;
  } else {
    pthread_detach(thread);
  }
}

std::string title_versions_data(bool fresh) {
  if (fresh)
    load_title_versions();

  std::lock_guard<std::mutex> guard(versions_lock);

  return std::string(kScriptGlobal) + ".__nexhenVersions = " + versions_text +
         ";\n";
}

std::string home_folders_data(unsigned *version) {
  std::lock_guard<std::mutex> guard(folders_lock);

  refresh_game_icons();
  drop_uninstalled(false);

  std::vector<Folder> folders = load_folders();

  if (version)
    *version = folders_version;

  hen_log(DEBUG, "[Folders] Giving a new app version %u: %s", folders_version,
          describe_folders(folders).c_str());
  refresh_title_versions();

  return std::string(kScriptGlobal) + ".__nexhenFolders = " +
         folders_json(folders, true).dump(-1, ' ', true) + ";\n" +
         std::string(kScriptGlobal) +
         ".__nexhenFoldersVersion = " + std::to_string(folders_version) +
         ";\n" +
         std::string(kScriptGlobal) + ".__nexhenGameIcons = " +
         game_icons_json().dump(-1, ' ', true) + ";\n" +
         std::string(kScriptGlobal) + ".__nexhenIconsVersion = " +
         std::to_string(icons_version) + ";\n" +
         home_running_data() + title_versions_data(false);
}

std::string home_folders_update(unsigned instance, unsigned seen,
                                unsigned seen_icons, unsigned *version) {
  std::lock_guard<std::mutex> guard(folders_lock);
  static auto next_check = std::chrono::steady_clock::time_point{};
  auto now = std::chrono::steady_clock::now();

  if (now >= next_check) {
    next_check = now + kInstalledCheck;
    drop_uninstalled(true);
    refresh_game_icons();
  }

  *version = folders_version;
  std::string running;
  bool media = false;
  std::string running_script = home_running_data(&running, &media);
  std::string state = running + (media ? "|media" : "|game") +
                      (show_title_ids.load() ? "|ids" : "") +
                      (hide_psn_tiles.load() ? "|nopsn" : "") + "|" +
                      std::to_string(versions_generation.load());
  auto previous = running_sync_state.find(instance);
  bool running_changed =
      previous == running_sync_state.end() || previous->second != state;

  bool check_icons = seen_icons != ~0u;
  if (!running_changed && seen == folders_version &&
      (!check_icons || seen_icons == icons_version))
    return {};

  if (running_changed) {
    running_sync_state[instance] = state;
    refresh_title_versions();
  }

  hen_log(DEBUG,
          "[Folders] Updating instance %u: it has version %u, the list is at "
          "%u, running app %s%s",
          instance, seen, folders_version, state.c_str(),
          running_changed ? " (changed)" : "");

  std::string script = running_changed
                           ? running_script + title_versions_data(false)
                           : std::string();

  if (seen != folders_version ||
      (check_icons && seen_icons != icons_version))
    script += std::string(kScriptGlobal) + ".__nexhenFoldersSync(" +
              folders_json(load_folders(), true).dump(-1, ' ', true) + ", " +
              std::to_string(folders_version) + ", " +
              game_icons_json().dump(-1, ' ', true) + ", " +
              std::to_string(icons_version) + ");\n";

  return script;
}

void refresh_home_folders() {
  std::lock_guard<std::mutex> guard(folders_lock);

  folders_changed();
}

void home_folders_synced(unsigned version) {
  std::lock_guard<std::mutex> guard(folders_lock);

  if (version == folders_version) {
    if (sync_pending)
      hen_log(DEBUG, "[Folders] The home screen took version %u", version);

    sync_pending = false;
  }
}

void remember_folder_options(const std::string &title) {
  if (!valid_title(title)) {
    hen_log(WARN, "[Folders] Options pressed on %s, not a title id",
            title.c_str());
    return;
  }

  hen_log(DEBUG, "[Folders] Options pressed on %s", title.c_str());

  std::lock_guard<std::mutex> guard(folders_lock);

  active_menu_title.clear();
  options_title = title;
  options_time = std::chrono::steady_clock::now();
}

FolderMenuStep folder_menu_step(const std::string &title,
                                std::string *folder_title) {
  std::lock_guard<std::mutex> guard(folders_lock);
  auto now = std::chrono::steady_clock::now();

  if (!active_menu_title.empty() && now < menu_until &&
      (title.empty() || title == active_menu_title))
    return FolderMenuStep::Drop;

  active_menu_title.clear();

  if (options_title.empty())
    return FolderMenuStep::None;

  if (now - options_time > kOptionsWindow) {
    hen_log(INFO, "[Folders] The Options press on %s expired before a menu",
            options_title.c_str());
    options_title.clear();
    return FolderMenuStep::None;
  }

  if (!title.empty() && title != options_title)
    return FolderMenuStep::None;

  hen_log(DEBUG, "[Folders] Building the folder menu for %s",
          options_title.c_str());

  if (folder_title)
    *folder_title = options_title;

  active_menu_title.swap(options_title);
  menu_until = now + kMenuBuildWindow;

  return FolderMenuStep::Start;
}

std::vector<FolderSummary> folder_list() {
  std::lock_guard<std::mutex> guard(folders_lock);

  return load_folders();
}

bool folder_order_move(const std::string &safe_name, int delta) {
  std::lock_guard<std::mutex> guard(folders_lock);
  if (safe_name.empty() || delta != -1 && delta != 1)
    return false;

  std::vector<Folder> folders = load_folders();
  auto current = std::find_if(
      folders.begin(), folders.end(), [&](const Folder &folder) {
        return folder_custom_name(folder.name) == safe_name;
      });
  if (current == folders.end())
    return false;

  const int slot = (int)std::distance(folders.begin(), current);
  const int target = slot + delta;
  if (target < 0 || (size_t)target >= folders.size())
    return false;

  std::swap(folders[slot], folders[target]);
  if (!save_folders_pruning_empty(folders)) {
    hen_log(ERROR, "[Folders] Could not persist folder order; move rolled back");
    return false;
  }

  folders_changed();
  return true;
}

void pick_new_folder() {
  std::string title;
  std::string suggested_name;
  bool limit_reached = false;

  {
    std::lock_guard<std::mutex> guard(folders_lock);

    if (!pick_title.empty() &&
        std::chrono::steady_clock::now() - pick_time <= kPickWindow)
      title = pick_title;

    pick_title.clear();
  }

  if (title.empty()) {
    hen_log(WARN, "[Folders] No game is waiting for a folder");
    return;
  }

  {
    std::lock_guard<std::mutex> guard(folders_lock);
    std::vector<Folder> folders = load_folders();

    if (folders.size() >= kMaxFolders) {
      pick_title = title;
      pick_time = std::chrono::steady_clock::now();
      limit_reached = true;
    } else {
      new_folder_title = title;
      suggested_name = next_name(folders);
    }
  }

  if (limit_reached) {
    hen_log(WARN, "[Folders] No room for a new folder for %s; %zu is the limit",
            title.c_str(), kMaxFolders);

    const std::string limit = "You already have the most folders " NAME
                              " supports (" +
                              std::to_string(kMaxFolders) + ").";
    const std::string notice =
        limit + " Delete a folder or move games into an existing one.";

    if (!show_message_dialog(current_setting_page(), "Folders", notice.c_str(),
                             "OK"))
      ui_notify(limit.c_str());
    return;
  }

  hen_log(INFO, "[Folders] New folder for %s waits for its name",
          title.c_str());

  request_keyboard("Folder Name", suggested_name, kMaxNameBytes,
                   kNewFolderKeyboardFrames, true,
                   [](bool accepted, const std::string &text) {
                     if (!accepted) {
                       std::lock_guard<std::mutex> guard(folders_lock);
                       new_folder_title.clear();
                       hen_log(INFO, "[Folders] Folder creation cancelled");
                       return;
                     }

                     create_new_folder(text);
                   });

  close_pages = 1;
  close_wait = 0;
}
void request_search_keyboard(const std::string &current) {
  {
    std::lock_guard<std::mutex> guard(search_lock);

    search_initial = current;
    search_result.clear();
    search_state = -1;
  }

  request_keyboard("Search", current, kMaxNameBytes, 0, false,
                   [](bool accepted, const std::string &text) {
                     finish_search(text, accepted);
                   });
}

int take_search_result(std::string &text) {
  std::lock_guard<std::mutex> guard(search_lock);
  int state = search_state;

  if (state >= 0) {
    text = search_result;
    search_state = -1;
  }

  return state;
}

void close_folder_pages(int pages) {
  close_pages = pages;
  close_wait = 0;
}

void folder_draft_begin(int slot) {
  std::lock_guard<std::mutex> guard(folders_lock);
  std::vector<Folder> folders = load_folders();
  std::string title = pick_title;

  if (title.empty() ||
      std::chrono::steady_clock::now() - pick_time > kPickWindow || slot < 0 ||
      (size_t)slot >= folders.size()) {
    draft.active = false;
    hen_log(WARN, "[Folders] No game is waiting to be sorted into folder %d",
            slot);
    return;
  }

  const Folder &folder = folders[slot];

  if (draft.active && draft.slot == slot && draft.folder == folder.name &&
      draft.added == title && draft.titles.size() == folder.titles.size() + 1)
    return;

  hen_log(INFO, "[Folders] Sorting %s into %s (%lu title(s) there)",
          title.c_str(), folder.name.c_str(),
          (unsigned long)folder.titles.size());

  draft = FolderDraftView{};
  draft.active = true;
  draft.slot = slot;
  draft.folder = folder.name;
  draft.added = title;
  draft.titles.push_back(title);

  for (const std::string &member : folder.titles)
    if (member != title)
      draft.titles.push_back(member);
}

FolderDraftView folder_draft() {
  std::lock_guard<std::mutex> guard(folders_lock);

  return draft;
}

bool folder_game_select(int slot) {
  std::lock_guard<std::mutex> guard(folders_lock);

  if (!draft.active || !draft.edit || slot < 0 ||
      (size_t)slot >= draft.titles.size())
    return false;

  selected_folder_game = draft.titles[slot];
  return true;
}

std::string folder_game_selected() {
  std::lock_guard<std::mutex> guard(folders_lock);
  return selected_folder_game;
}

bool folder_game_move(int delta) {
  std::lock_guard<std::mutex> guard(folders_lock);

  if (!draft.active || !draft.edit || draft.folder.empty() ||
      selected_folder_game.empty() || (delta != -1 && delta != 1))
    return false;

  auto it = std::find(draft.titles.begin(), draft.titles.end(),
                      selected_folder_game);
  if (it == draft.titles.end())
    return false;

  const int slot = (int)std::distance(draft.titles.begin(), it);
  const int target = slot + delta;
  if (target < 0 || (size_t)target >= draft.titles.size())
    return false;

  std::vector<Folder> folders = load_folders();
  auto folder = std::find_if(folders.begin(), folders.end(),
                             [&](const Folder &item) {
                               return item.name == draft.folder;
                             });
  if (folder == folders.end())
    return false;

  std::swap(draft.titles[slot], draft.titles[target]);
  folder->titles = draft.titles;

  if (!save_folders_pruning_empty(folders)) {
    std::swap(draft.titles[slot], draft.titles[target]);
    hen_log(ERROR, "[Folders] Could not persist game order; move rolled back");
    return false;
  }

  folders_changed();
  return true;
}

bool folder_game_remove() {
  std::lock_guard<std::mutex> guard(folders_lock);

  if (!draft.active || !draft.edit || draft.folder.empty() ||
      selected_folder_game.empty())
    return false;

  auto it = std::find(draft.titles.begin(), draft.titles.end(),
                      selected_folder_game);
  if (it == draft.titles.end())
    return false;

  std::vector<Folder> folders = load_folders();
  int index = -1;
  for (size_t i = 0; i < folders.size(); i++)
    if (folders[i].name == draft.folder) {
      index = (int)i;
      break;
    }

  if (index < 0)
    return false;

  const std::string removed = selected_folder_game;
  std::vector<std::string> updated = draft.titles;
  std::erase(updated, removed);
  folders[index].titles = updated;

  if (!save_folders_pruning_empty(folders)) {
    hen_log(ERROR, "[Folders] Could not persist removal of %s; keeping it",
            removed.c_str());
    return false;
  }

  draft.titles = std::move(updated);
  selected_folder_game.clear();

  if (draft.titles.empty()) {
    draft = FolderDraftView{};
    close_folder_pages(1);
  }

  folders_changed();
  hen_log(INFO, "[Folders] Removed %s and saved folder immediately",
          removed.c_str());
  return true;
}

bool folder_edit_save() {
  std::lock_guard<std::mutex> guard(folders_lock);

  if (!draft.active || !draft.edit || draft.folder.empty()) {
    hen_log(WARN, "[Folders] No folder is active for editing");
    return false;
  }

  std::vector<Folder> folders = load_folders();
  int index = -1;

  for (size_t i = 0; i < folders.size(); i++) {
    if (folders[i].name == draft.folder) {
      index = (int)i;
      break;
    }
  }

  if (index < 0) {
    hen_log(ERROR, "[Folders] The folder being edited no longer exists");
    return false;
  }

  std::vector<std::string> titles;

  for (const std::string &title : draft.titles) {
    if (valid_title(title) && titles.size() < kMaxTitles &&
        std::find(titles.begin(), titles.end(), title) == titles.end())
      titles.push_back(title);
  }

  for (size_t i = 0; i < folders.size(); i++) {
    if ((int)i == index)
      continue;

    for (const std::string &title : titles)
      std::erase(folders[i].titles, title);
  }

  folders[index].titles = titles;

  if (!save_folders_pruning_empty(folders)) {
    hen_log(ERROR, "[Folders] Could not write %s", HOME_FOLDERS_FILE);
    return false;
  }

  if (titles.empty()) {
    draft = FolderDraftView{};
    selected_folder_game.clear();
    close_folder_pages(1);
  } else {
    draft.titles = std::move(titles);
    selected_folder_game.clear();
  }

  folders_changed();

  hen_log(INFO, "[Folders] Saved %s with %lu title(s)",
          draft.folder.c_str(), (unsigned long)draft.titles.size());

  return true;
}


bool folder_delete_prepare() {
  std::lock_guard<std::mutex> guard(folders_lock);

  if (!draft.active || !draft.edit || draft.folder.empty()) {
    hen_log(WARN, "[Folders] No folder is active for deletion");
    return false;
  }

  std::vector<Folder> folders = load_folders();

  auto it = std::find_if(
      folders.begin(), folders.end(),
      [](const Folder &folder) { return folder.name == draft.folder; });

  if (it == folders.end()) {
    hen_log(ERROR, "[Folders] Folder selected for deletion no longer exists");
    return false;
  }

  pending_folder_delete = draft.folder;
  return true;
}

void folder_delete_cancel() {
  std::lock_guard<std::mutex> guard(folders_lock);
  pending_folder_delete.clear();
}

bool folder_delete_confirm() {
  std::lock_guard<std::mutex> guard(folders_lock);

  if (pending_folder_delete.empty()) {
    hen_log(WARN, "[Folders] No pending folder deletion");
    return false;
  }

  const std::string folder_name = pending_folder_delete;
  const std::string safe = folder_custom_name(folder_name);

  if (safe.empty()) {
    hen_log(ERROR, "[Folders] Invalid folder image name");
    pending_folder_delete.clear();
    return false;
  }

  std::vector<Folder> folders = load_folders();

  auto it = std::find_if(
      folders.begin(), folders.end(),
      [&folder_name](const Folder &folder) {
        return folder.name == folder_name;
      });

  if (it == folders.end()) {
    hen_log(ERROR, "[Folders] Folder no longer exists");
    pending_folder_delete.clear();
    return false;
  }

  const std::string source = std::string(kPfmFolders) + safe + ".png";
  std::string destination;
  bool copied = false;
  struct stat source_stat {};

  if (lstat(source.c_str(), &source_stat) == 0) {
    constexpr size_t kMaxFolderIconBytes = 64 * 1024 * 1024;

    if (!S_ISREG(source_stat.st_mode) ||
        source_stat.st_size <= 0 ||
        (uint64_t)source_stat.st_size > kMaxFolderIconBytes ||
        !valid_png(source)) {
      hen_log(ERROR, "[Folders] Refusing deletion: invalid folder icon");
      pending_folder_delete.clear();
      return false;
    }

    int input = open(source.c_str(), O_RDONLY);

    if (input < 0) {
      hen_log(ERROR, "[Folders] Cannot open folder icon: %s",
              sce_error(errno).c_str());
      pending_folder_delete.clear();
      return false;
    }

    struct stat opened_stat {};

    bool read_ok =
        fstat(input, &opened_stat) == 0 &&
        S_ISREG(opened_stat.st_mode) &&
        opened_stat.st_dev == source_stat.st_dev &&
        opened_stat.st_ino == source_stat.st_ino &&
        opened_stat.st_size == source_stat.st_size;

    std::vector<uint8_t> bytes;

    if (read_ok) {
      bytes.resize((size_t)opened_stat.st_size);
      read_ok = read_all(input, bytes.data(), bytes.size()) == bytes.size();
    }

    if (close(input) != 0)
      read_ok = false;

    if (!read_ok) {
      hen_log(ERROR, "[Folders] Could not read folder icon completely");
      pending_folder_delete.clear();
      return false;
    }

    if ((mkdir(kPfmRoot, 0777) != 0 && errno != EEXIST) ||
        (mkdir(kPfmImages, 0777) != 0 && errno != EEXIST)) {
      hen_log(ERROR, "[Folders] Cannot prepare images directory: %s",
              sce_error(errno).c_str());
      pending_folder_delete.clear();
      return false;
    }

    chmod(kPfmRoot, 0777);
    chmod(kPfmImages, 0777);

    int output = -1;

    for (unsigned suffix = 0; suffix <= 9999; suffix++) {
      std::string filename =
          safe + (suffix ? "_" + std::to_string(suffix) : "") + ".png";

      std::string candidate = std::string(kPfmImages) + filename;

      output = open(candidate.c_str(),
                    O_WRONLY | O_CREAT | O_EXCL, 0644);

      if (output >= 0) {
        destination = candidate;
        break;
      }

      if (errno != EEXIST) {
        hen_log(ERROR, "[Folders] Cannot reserve image destination: %s",
                sce_error(errno).c_str());
        pending_folder_delete.clear();
        return false;
      }
    }

    if (output < 0) {
      hen_log(ERROR, "[Folders] No free image filename is available");
      pending_folder_delete.clear();
      return false;
    }

    bool write_ok = write_all(output, bytes.data(), bytes.size());

    if (write_ok)
      write_ok = fsync(output) == 0;

    if (close(output) != 0)
      write_ok = false;

    if (!write_ok || !valid_png(destination)) {
      unlink(destination.c_str());
      hen_log(ERROR, "[Folders] Could not verify preserved folder icon");
      pending_folder_delete.clear();
      return false;
    }

    struct stat source_check {};

    if (lstat(source.c_str(), &source_check) != 0 ||
        !S_ISREG(source_check.st_mode) ||
        source_check.st_dev != source_stat.st_dev ||
        source_check.st_ino != source_stat.st_ino) {
      unlink(destination.c_str());
      hen_log(ERROR, "[Folders] Source icon changed during preservation");
      pending_folder_delete.clear();
      return false;
    }

    copied = true;

  } else if (errno != ENOENT) {
    hen_log(ERROR, "[Folders] Cannot inspect folder icon: %s",
            sce_error(errno).c_str());
    pending_folder_delete.clear();
    return false;
  }

  folders.erase(it);

  if (!save_folders(folders)) {
    if (copied)
      unlink(destination.c_str());

    hen_log(ERROR, "[Folders] Deletion cancelled: JSON save failed");
    pending_folder_delete.clear();
    return false;
  }

  if (copied) {
    struct stat final_source_check {};

    if (lstat(source.c_str(), &final_source_check) != 0 ||
        !S_ISREG(final_source_check.st_mode) ||
        final_source_check.st_dev != source_stat.st_dev ||
        final_source_check.st_ino != source_stat.st_ino) {
      hen_log(ERROR,
              "[Folders] Folder removed, but original icon changed; "
              "preserved copy remains in images/");
    } else if (unlink(source.c_str()) != 0) {
      hen_log(WARN,
              "[Folders] Folder removed, original icon remains in folders/: %s",
              sce_error(errno).c_str());
    }
  }

  draft = FolderDraftView{};
  selected_folder_game.clear();
  pending_folder_delete.clear();

  folder_image_target = 0;
  folder_image_target_id.clear();
  folder_image_source.clear();
  folder_image_entries.clear();

  folders_changed();
  close_folder_pages(1);

  hen_log(INFO, "[Folders] Deleted virtual folder %s; games untouched",
          folder_name.c_str());

  return true;
}

bool folder_game_restore_selected() {
  const std::string title = folder_game_selected();

  if (!valid_title(title)) {
    hen_log(WARN, "[Folders] Invalid selected title for restoration");
    return false;
  }

  const std::string source = std::string(kPfmGames) + title + ".png";
  struct stat source_stat {};

  if (lstat(source.c_str(), &source_stat) != 0) {
    if (errno != ENOENT) {
      hen_log(ERROR, "[Folders] Cannot inspect custom game icon: %s",
              sce_error(errno).c_str());
      return false;
    }
  } else if (S_ISREG(source_stat.st_mode) && valid_png(source)) {
    constexpr size_t kMaxRestoredIconBytes = 64 * 1024 * 1024;

    if (source_stat.st_size <= 0 ||
        (uint64_t)source_stat.st_size > kMaxRestoredIconBytes) {
      hen_log(ERROR, "[Folders] Custom game icon has an invalid size");
      return false;
    }

    int input = open(source.c_str(), O_RDONLY);

    if (input < 0) {
      hen_log(ERROR, "[Folders] Cannot open custom game icon: %s",
              sce_error(errno).c_str());
      return false;
    }

    struct stat opened_stat {};
    bool read_ok = fstat(input, &opened_stat) == 0 &&
                   S_ISREG(opened_stat.st_mode) &&
                   opened_stat.st_size == source_stat.st_size &&
                   opened_stat.st_dev == source_stat.st_dev &&
                   opened_stat.st_ino == source_stat.st_ino;

    std::vector<uint8_t> bytes;

    if (read_ok) {
      bytes.resize((size_t)opened_stat.st_size);
      read_ok = read_all(input, bytes.data(), bytes.size()) == bytes.size();
    }

    if (close(input) != 0)
      read_ok = false;

    if (!read_ok) {
      hen_log(ERROR, "[Folders] Could not read the complete custom icon");
      return false;
    }

    if (mkdir(kPfmRoot, 0777) != 0 && errno != EEXIST) {
      hen_log(ERROR, "[Folders] Could not create PFM root");
      return false;
    }

    if (mkdir(kPfmImages, 0777) != 0 && errno != EEXIST) {
      hen_log(ERROR, "[Folders] Could not create images directory");
      return false;
    }

    chmod(kPfmRoot, 0777);
    chmod(kPfmImages, 0777);

    bool moved = false;

    for (unsigned suffix = 0; suffix < 10000; suffix++) {
      std::string filename = title;

      if (suffix)
        filename += "_" + std::to_string(suffix);

      filename += ".png";

      const std::string destination =
          std::string(kPfmImages) + filename;

      // O_EXCL reserva el nombre sin sobrescribir archivos existentes.
      int output =
          open(destination.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0644);

      if (output < 0) {
        if (errno == EEXIST)
          continue;

        hen_log(ERROR, "[Folders] Cannot reserve image destination: %s",
                sce_error(errno).c_str());
        return false;
      }

      bool write_ok =
          write_all(output, bytes.data(), bytes.size()) &&
          fsync(output) == 0;

      if (close(output) != 0)
        write_ok = false;

      if (!write_ok) {
        unlink(destination.c_str());
        hen_log(ERROR, "[Folders] Could not preserve custom game icon");
        return false;
      }

      // Validar el PNG de destino antes de retirar el original.
      if (!valid_png(destination)) {
        unlink(destination.c_str());
        hen_log(ERROR,
                "[Folders] Preserved image copy failed PNG validation");
        return false;
      }

      // Comprobar que la ruta original sigue apuntando al archivo leído.
      struct stat current_source_stat {};

      if (lstat(source.c_str(), &current_source_stat) != 0 ||
          !S_ISREG(current_source_stat.st_mode) ||
          current_source_stat.st_dev != opened_stat.st_dev ||
          current_source_stat.st_ino != opened_stat.st_ino) {
        unlink(destination.c_str());
        hen_log(ERROR,
                "[Folders] Original game icon changed during restoration");
        return false;
      }

      // El original solo se elimina después de validar la copia.
      if (unlink(source.c_str()) != 0) {
        unlink(destination.c_str());
        hen_log(ERROR, "[Folders] Could not remove original game icon");
        return false;
      }

      moved = true;
      hen_log(INFO, "[Folders] Restored icon to %s",
              destination.c_str());
      break;
    }

    if (!moved) {
      hen_log(ERROR, "[Folders] No free image filename available");
      return false;
    }
  } else {
    hen_log(WARN,
            "[Folders] Custom game icon is invalid or not a regular file; "
            "keeping original");
  }

  // Reutilizar el sistema de nombres original de nexHEN.
  restore_title_name(title);

  refresh_game_icons();
  refresh_home_folders();

  hen_log(INFO, "[Folders] Restoration requested for %s", title.c_str());
  return true;
}

int folder_draft_swap(int slot, int delta) {
  std::lock_guard<std::mutex> guard(folders_lock);
  const int count = (int)draft.titles.size();
  const int target = slot + delta;

  if (!draft.active || slot < 0 || slot >= count || target < 0 ||
      target >= count)
    return -1;

  // Add-to-folder is still a draft; do not persist a pending membership change
  // until the user confirms it. Existing-folder edits are saved per move.
  if (!draft.edit) {
    std::swap(draft.titles[slot], draft.titles[target]);
    return target;
  }

  std::vector<Folder> folders = load_folders();
  int index = -1;
  for (size_t i = 0; i < folders.size(); i++)
    if (folders[i].name == draft.folder) {
      index = (int)i;
      break;
    }

  if (index < 0)
    return -1;

  std::swap(draft.titles[slot], draft.titles[target]);
  folders[index].titles = draft.titles;

  if (!save_folders_pruning_empty(folders)) {
    std::swap(draft.titles[slot], draft.titles[target]);
    hen_log(ERROR, "[Folders] Could not persist folder order; move rolled back");
    return -1;
  }

  folders_changed();
  return target;
}

bool folder_draft_commit() {
  std::lock_guard<std::mutex> guard(folders_lock);

  if (!draft.active) {
    hen_log(WARN, "[Folders] Nothing is being sorted, nothing to save");
    return false;
  }

  hen_log(INFO, "[Folders] Saving %s with %lu title(s)", draft.folder.c_str(),
          (unsigned long)draft.titles.size());

  std::vector<Folder> folders = load_folders();
  int index = -1;

  for (size_t i = 0; i < folders.size(); i++)
    if (index < 0 && folders[i].name == draft.folder)
      index = (int)i;

  if (index < 0) {
    draft.active = false;
    hen_log(ERROR, "[Folders] The folder being sorted is gone");
    return false;
  }

  std::vector<std::string> titles;

  for (const std::string &title : draft.titles)
    if (valid_title(title) && titles.size() < kMaxTitles &&
        std::find(titles.begin(), titles.end(), title) == titles.end())
      titles.push_back(title);

  for (size_t i = 0; i < folders.size(); i++)
    if ((int)i != index)
      for (const std::string &title : titles)
        std::erase(folders[i].titles, title);

  folders[index].titles = titles;


  if (!save_folders_pruning_empty(folders)) {
    hen_log(ERROR, "[Folders] Could not write %s", HOME_FOLDERS_FILE);
    return false;
  }

  draft.active = false;
  pick_title.clear();
  selected_folder_game.clear();
  if (titles.empty())
    close_folder_pages(1);

  folders_changed();

  return true;
}

void run_pending_folder_edit() {
  run_folder_sync_fallback();
  run_page_closing();
  run_go_home();
}

void folder_note_spaces(const std::string &text) {
  size_t gap = text.find(' ');

  if (gap == std::string::npos)
    return;

  std::string space = text.substr(0, gap);
  char mark = space == "media" ? 'm' : space == "game" ? 'g' : 0;

  if (!mark)
    return;

  std::lock_guard<std::mutex> guard(spaces_lock);
  size_t at = gap + 1;

  while (at < text.size()) {
    size_t end = text.find(',', at);

    if (end == std::string::npos)
      end = text.size();

    std::string title = text.substr(at, end - at);

    if (valid_title(title))
      title_spaces[title] = mark;

    at = end + 1;
  }
}

bool folder_matches_pick(const FolderSummary &folder) {
  std::string title;

  {
    std::lock_guard<std::mutex> guard(folders_lock);

    title = pick_title;
  }

  std::lock_guard<std::mutex> guard(spaces_lock);
  auto mine = title_spaces.find(title);

  if (mine == title_spaces.end())
    return true;

  for (const std::string &member : folder.titles) {
    auto theirs = title_spaces.find(member);

    if (theirs != title_spaces.end())
      return theirs->second == mine->second;
  }

  return true;
}

#endif


bool folder_image_begin_game(const std::string &title) {
  if (!valid_title(title))
    return false;

  bool installed_in_folder = false;
  for (const FolderSummary &folder : folder_list())
    if (std::find(folder.titles.begin(), folder.titles.end(), title) !=
        folder.titles.end()) {
      installed_in_folder = true;
      break;
    }

  if (!installed_in_folder) {
    hen_log(WARN, "[Folders] Refusing custom image for game outside PFM: %s",
            title.c_str());
    return false;
  }

  folder_image_target = 1;
  folder_image_target_id = title;
  folder_image_source.clear();
  folder_image_entries.clear();
  folder_image_set_source(-1);
  return true;
}

bool folder_image_begin_folder(const std::string &name) {
  if (name.empty())
    return false;

  const std::vector<FolderSummary> folders = folder_list();
  auto found = std::find_if(folders.begin(), folders.end(),
                            [&](const FolderSummary &folder) {
                              return folder.name == name;
                            });
  if (found == folders.end())
    return false;

  const std::string safe = folder_custom_name(name);
  if (safe.empty())
    return false;

  for (const FolderSummary &folder : folders) {
    if (folder.name != name && folder_custom_name(folder.name) == safe) {
      hen_log(WARN,
              "[Folders] Image name collision between '%s' and '%s'",
              name.c_str(), folder.name.c_str());
      return false;
    }
  }

  folder_image_target = 2;
  folder_image_target_id = name;
  folder_image_source.clear();
  folder_image_entries.clear();
  folder_image_set_source(-1);
  return true;
}

bool folder_image_begin_folder() {
  const FolderDraftView current = folder_draft();
  return current.active && current.edit &&
         folder_image_begin_folder(current.folder);
}

static void append_folder_image_directory(const std::string &directory) {
  struct stat directory_stat {};
  if (stat(directory.c_str(), &directory_stat) ||
      !S_ISDIR(directory_stat.st_mode))
    return;

  std::vector<std::string> names;
  if (!list_dir(directory, names))
    return;

  std::sort(names.begin(), names.end());
  for (const std::string &name : names) {
    if (name.size() < 5 || name[0] == '.')
      continue;

    std::string extension = name.substr(name.size() - 4);
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    if (extension != ".png")
      continue;

    const std::string path = directory + name;
    struct stat candidate {};
    if (stat(path.c_str(), &candidate) || !S_ISREG(candidate.st_mode) ||
        candidate.st_size <= 0 ||
        candidate.st_size > 64 * 1024 * 1024 || !valid_png(path))
      continue;

    bool duplicate = false;
    for (const std::string &existing : folder_image_entries) {
      if (existing == path) {
        duplicate = true;
        break;
      }
      struct stat previous {};
      if (stat(existing.c_str(), &previous) == 0 &&
          previous.st_dev == candidate.st_dev &&
          previous.st_ino == candidate.st_ino) {
        duplicate = true;
        break;
      }
    }

    if (!duplicate)
      folder_image_entries.push_back(path);
  }
}

void folder_image_set_source(int usb_index) {
  folder_image_entries.clear();

  if (usb_index < 0) {
    folder_image_source = DATA_DIR "PS5 Folder Manager/images/";
  } else {
    if (usb_index > 7) {
      folder_image_source.clear();
      return;
    }
    folder_image_source = "/mnt/usb" + std::to_string(usb_index) + "/";
  }

  append_folder_image_directory(folder_image_source);
}

void folder_image_add_usb(int usb_index) {
  if (usb_index < 0 || usb_index > 7)
    return;

  const std::string directory = "/mnt/usb" + std::to_string(usb_index) + "/";
  append_folder_image_directory(directory);
}
std::vector<std::string> folder_image_files() {
  return folder_image_entries;
}

bool folder_image_restore() {
  if (folder_image_target == 1) {
    const std::string title = folder_image_target_id;
    if (!valid_title(title))
      return false;

    const std::string source = std::string(kPfmGames) + title + ".png";
    struct stat source_stat {};
    if (lstat(source.c_str(), &source_stat) == 0) {
      if (!S_ISREG(source_stat.st_mode))
        return false;

      if ((mkdir(kPfmRoot, 0777) != 0 && errno != EEXIST) ||
          (mkdir(kPfmImages, 0777) != 0 && errno != EEXIST))
        return false;
      chmod(kPfmRoot, 0777);
      chmod(kPfmImages, 0777);

      bool preserved = false;
      for (unsigned suffix = 0; suffix <= 9999; ++suffix) {
        const std::string name =
            title + (suffix ? "_" + std::to_string(suffix) : "") + ".png";
        const std::string destination = std::string(kPfmImages) + name;
        if (link(source.c_str(), destination.c_str()) == 0) {
          if (unlink(source.c_str()) == 0) {
            preserved = true;
            break;
          }
          unlink(destination.c_str());
          return false;
        }
        if (errno != EEXIST)
          return false;
      }
      if (!preserved)
        return false;
    } else if (errno != ENOENT) {
      return false;
    }

  } else if (folder_image_target == 2) {
    const std::string safe = folder_custom_name(folder_image_target_id);
    if (safe.empty())
      return false;

    const std::vector<FolderSummary> folders = folder_list();
    if (std::none_of(folders.begin(), folders.end(),
                     [&](const FolderSummary &folder) {
                       return folder.name == folder_image_target_id;
                     }))
      return false;

    const std::string custom = std::string(kPfmFolders) + safe + ".png";
    if (unlink(custom.c_str()) != 0 && errno != ENOENT)
      return false;
  } else {
    return false;
  }

  hen_log(INFO, "[Folders] Restored original image for %s",
          folder_image_target_id.c_str());
  folder_image_target = 0;
  folder_image_target_id.clear();
  folder_image_entries.clear();
  folder_image_source.clear();
  refresh_game_icons();
  refresh_home_folders();
  return true;
}

bool folder_image_select(size_t index) {
  if (index >= folder_image_entries.size() ||
      (folder_image_target != 1 && folder_image_target != 2))
    return false;

  const std::string source = folder_image_entries[index];

  if (!valid_png(source))
    return false;

  struct stat source_stat {};
  if (stat(source.c_str(), &source_stat) ||
      !S_ISREG(source_stat.st_mode) ||
      source_stat.st_size <= 0 ||
      source_stat.st_size > 64 * 1024 * 1024)
    return false;

  const size_t size = (size_t)source_stat.st_size;
  std::vector<uint8_t> data(size);

  int fd = open(source.c_str(), O_RDONLY);
  if (fd < 0)
    return false;

  const size_t received = read_all(fd, data.data(), size);
  const int close_result = close(fd);

  if (received != size || close_result)
    return false;

  std::string destination;

  if (folder_image_target == 1) {
    if (!valid_title(folder_image_target_id))
      return false;

    destination =
        std::string(DATA_DIR) + "PS5 Folder Manager/games/" +
        folder_image_target_id + ".png";
  } else {
    const std::string safe = folder_custom_name(folder_image_target_id);
    if (safe.empty())
      return false;

    destination =
        std::string(DATA_DIR) + "PS5 Folder Manager/folders/" +
        safe + ".png";
  }

  const std::string root = DATA_DIR "PS5 Folder Manager/";
  const std::string directory =
      folder_image_target == 1 ? root + "games/" : root + "folders/";

  mkdir(root.c_str(), 0777);
  chmod(root.c_str(), 0777);
  mkdir(directory.c_str(), 0777);
  chmod(directory.c_str(), 0777);

  // Write beside the destination and atomically replace it only after
  // the complete PNG has been flushed and validated. The previous icon stays
  // untouched if any step before rename fails.
  const std::string temporary =
      destination + ".pfm-tmp-" + std::to_string((unsigned)getpid());
  int output = open(temporary.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0666);
  if (output < 0)
    return false;

  bool write_ok = write_all(output, data.data(), data.size());
  if (write_ok)
    write_ok = fsync(output) == 0;
  if (close(output) != 0)
    write_ok = false;

  if (!write_ok || !valid_png(temporary)) {
    unlink(temporary.c_str());
    hen_log(ERROR, "[Folders] Temporary image failed validation: %s",
            destination.c_str());
    return false;
  }

  if (rename(temporary.c_str(), destination.c_str()) != 0) {
    const int error = errno;
    unlink(temporary.c_str());
    hen_log(ERROR, "[Folders] Atomic image replacement failed (%d): %s",
            error, destination.c_str());
    return false;
  }

  // The temporary file was fully validated before the atomic rename.
  // Avoid a post-rename failure path that could no longer restore the old file.
  hen_log(INFO, "[Folders] Custom image saved: %s", destination.c_str());

  folder_image_target = 0;
  folder_image_target_id.clear();
  folder_image_entries.clear();
  folder_image_source.clear();

  refresh_game_icons();
  refresh_home_folders();
  return true;
}
