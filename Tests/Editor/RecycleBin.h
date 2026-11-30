#pragma once

// La papelera de Windows en las pruebas de ED-04 (4C.3): encuentra una carpeta que la prueba envió y la devuelve a su sitio,
// como «Restaurar» en el Explorador de Windows. Solo mira los elementos de la prueba; el resto de la papelera no se toca.
#include "Editor/ProjectStore.h"
#include "ProjectGenerator/Text.h"

#include <cstdio>
#include <filesystem>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

namespace RecycleBin {
  // true si encontró la carpeta (por su ruta de origen) y el shell aceptó restaurarla; la restauración puede tardar un poco.
  inline bool Restore(const std::filesystem::path &original) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    bool restored = false;
    IShellItem *bin = nullptr;
    IEnumShellItems *items = nullptr;
    const HRESULT found = SHGetKnownFolderItem(FOLDERID_RecycleBinFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&bin));
    const HRESULT listed = SUCCEEDED(found) ? bin->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&items)) : found;
    if (SUCCEEDED(listed)) {
      const PROPERTYKEY deletedFrom = {{0x9B174B33, 0x40FF, 0x11D2, {0xA2, 0x7E, 0x00, 0xC0, 0x4F, 0xC3, 0x08, 0x71}}, 2}; // PKEY_Recycle_DeletedFrom
      IShellItem *item = nullptr;
      while (!restored && items->Next(1, &item, nullptr) == S_OK) {
        PWSTR name = nullptr;
        IShellItem2 *details = nullptr;
        PWSTR from = nullptr;
        // El shell da el nombre con la ruta de origen completa; en otras versiones, solo el nombre.
        const HRESULT named = item->GetDisplayName(SIGDN_NORMALDISPLAY, &name);
        if (SUCCEEDED(named) && (AeEditor::SameRoot(std::filesystem::path(name), original) || original.filename().wstring() == name)) {
          const bool origin = SUCCEEDED(item->QueryInterface(IID_PPV_ARGS(&details))) && SUCCEEDED(details->GetString(deletedFrom, &from));
          IContextMenu *menu = nullptr;
          if ((!origin || AeEditor::SameRoot(std::filesystem::path(from), original.parent_path())) &&
              SUCCEEDED(item->BindToHandler(nullptr, BHID_SFUIObject, IID_PPV_ARGS(&menu)))) {
            HMENU popup = CreatePopupMenu();
            const HRESULT queried = menu->QueryContextMenu(popup, 0, 1, 0x7FFF, CMF_NORMAL);
            CMINVOKECOMMANDINFO invoke{};
            invoke.cbSize = sizeof(invoke);
            invoke.fMask = CMIC_MASK_FLAG_NO_UI;
            invoke.lpVerb = "undelete"; // el verbo de «Restaurar», igual en todos los idiomas
            invoke.nShow = SW_HIDE;
            const HRESULT invoked = SUCCEEDED(queried) ? menu->InvokeCommand(&invoke) : queried;
            std::printf("papelera: %s, restaurar 0x%08lX\n", AeProject::Text::PathToUtf8(original.filename()).c_str(), static_cast<unsigned long>(invoked));
            restored = SUCCEEDED(invoked);
            DestroyMenu(popup);
            menu->Release();
          }
        }
        CoTaskMemFree(from);
        CoTaskMemFree(name);
        if (details != nullptr) {
          details->Release();
        }
        item->Release();
      }
    }
    if (items != nullptr) {
      items->Release();
    }
    if (bin != nullptr) {
      bin->Release();
    }
    if (SUCCEEDED(com)) {
      CoUninitialize();
    }
    // La restauración la hace el shell: se espera a que la carpeta vuelva, hasta cinco segundos.
    for (int wait = 0; restored && wait < 100 && !std::filesystem::exists(original); ++wait) {
      Sleep(50);
    }
    return restored && std::filesystem::exists(original);
  }
} // namespace RecycleBin
#endif
