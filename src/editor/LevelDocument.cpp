#include "LevelDocument.h"
#include "Resource.h"
#include "WinTheme.h"
#include "common/Level.h"

#include <algorithm>
#include <stdexcept>
#include <vector>
#include <uxtheme.h>

namespace editor
{
namespace fs = std::filesystem;

namespace
{
// Find the source tree even when launched by Explorer from build/bin/Debug.
fs::path levelsDirectory()
{
    std::wstring exe(32768, L'\0');
    const auto count = GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size()));
    if (!count || count == exe.size()) throw std::runtime_error("Cannot locate the editor.");
    exe.resize(count);
    const auto bin = fs::path(exe).parent_path();
    std::error_code ec;
    for (auto root : {bin, fs::current_path(ec)}) {
        while (!root.empty()) {
            if (fs::is_regular_file(root / "CMakeLists.txt", ec) &&
                fs::is_regular_file(root / "src/editor/main.cpp", ec)) {
                return root / "assets/levels";
            }
            if (root == root.parent_path()) break;
            root = root.parent_path();
        }
    }
    return bin / "assets/levels";
}

void showError(HWND owner, const fs::path& path, const std::exception& error)
{
    const char* message = error.what();
    std::wstring text(message, message + std::char_traits<char>::length(message));
    if (!path.empty()) text += L"\n\n" + path.wstring();
    MessageBoxW(owner, text.c_str(), L"Tykal Editor", MB_OK | MB_ICONERROR);
}

enum class Action { Open, New, Save };

struct LevelDialog
{
    Action action;
    fs::path directory;
    std::vector<std::wstring> names;
    fs::path selected;

    void filter(HWND dialog)
    {
        wchar_t query[256]{};
        GetDlgItemTextW(dialog, IDC_LEVEL_EDIT, query, 256);
        HWND list = GetDlgItem(dialog, IDC_LEVEL_LIST);
        SendMessageW(list, WM_SETREDRAW, FALSE, 0);
        SendMessageW(list, LB_RESETCONTENT, 0, 0);
        for (const auto& name : names) {
            if (*query && FindStringOrdinal(FIND_FROMSTART, name.c_str(), -1, query, -1, TRUE) < 0) {
                continue;
            }
            SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
        }
        const auto count = SendMessageW(list, LB_GETCOUNT, 0, 0);
        if (count > 0) SendMessageW(list, LB_SETCURSEL, 0, 0);
        SendMessageW(list, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(list, nullptr, TRUE);
        EnableWindow(GetDlgItem(dialog, IDOK), count > 0);
        std::wstring status = std::to_wstring(count) + (count == 1 ? L" level" : L" levels");
        if (names.empty()) status = L"No levels yet. Use File > New Level to create one.";
        else if (!count) status = L"No matching levels.";
        SetDlgItemTextW(dialog, IDC_LEVEL_STATUS, status.c_str());
    }

    void accept(HWND dialog)
    {
        if (action == Action::Open) {
            HWND list = GetDlgItem(dialog, IDC_LEVEL_LIST);
            const auto index = SendMessageW(list, LB_GETCURSEL, 0, 0);
            if (index == LB_ERR) return;
            const auto length = SendMessageW(list, LB_GETTEXTLEN, index, 0);
            if (length == LB_ERR) return;
            std::wstring name(length + 1, L'\0');
            SendMessageW(list, LB_GETTEXT, index, reinterpret_cast<LPARAM>(name.data()));
            name.resize(length);
            selected = directory / name;
        } else {
            wchar_t text[256]{};
            GetDlgItemTextW(dialog, IDC_LEVEL_EDIT, text, 256);
            selected = directory / tykal::levelFilename(text);
            if (fs::exists(selected)) {
                throw std::runtime_error("That level already exists. Choose another name.");
            }
        }
        EndDialog(dialog, IDOK);
    }

    static INT_PTR CALLBACK procedure(HWND dialog, UINT msg, WPARAM wp, LPARAM lp)
    {
        auto* state = reinterpret_cast<LevelDialog*>(GetWindowLongPtrW(dialog, DWLP_USER));
        if (msg == WM_INITDIALOG) {
            state = reinterpret_cast<LevelDialog*>(lp);
            SetWindowLongPtrW(dialog, DWLP_USER, lp);
        }
        if (!state) return FALSE;
        try {
            if (msg == WM_INITDIALOG) {
                WinTheme::styleDialog(dialog);
                SendDlgItemMessageW(dialog, IDC_LEVEL_EDIT, EM_SETLIMITTEXT, 255, 0);
                if (state->action == Action::Open) state->filter(dialog);
                if (state->action == Action::Save) {
                    SetWindowTextW(dialog, L"Save Level");
                    SetDlgItemTextW(dialog, IDOK, L"&Save");
                }
                return TRUE;
            }
            if (msg == WM_COMMAND) {
                const auto id = LOWORD(wp);
                if (id == IDCANCEL) EndDialog(dialog, IDCANCEL);
                else if (id == IDOK || (id == IDC_LEVEL_LIST && HIWORD(wp) == LBN_DBLCLK)) {
                    state->accept(dialog);
                } else if (id == IDC_LEVEL_EDIT && HIWORD(wp) == EN_CHANGE && state->action == Action::Open) {
                    state->filter(dialog);
                } else return FALSE;
                return TRUE;
            }
            return WinTheme::paintDialog(msg, wp, lp);
        } catch (const std::exception& error) {
            showError(dialog, state->directory, error);
            SetFocus(GetDlgItem(dialog, IDC_LEVEL_EDIT));
            return TRUE;
        }
    }

    bool run(HWND owner)
    {
        if (action == Action::Open) {
            fs::create_directories(directory);
            for (const auto& item : fs::directory_iterator(directory)) {
                if (_wcsicmp(item.path().extension().c_str(), L".lvl") == 0 &&
                    !item.is_symlink() && item.is_regular_file()) {
                    names.push_back(item.path().filename().wstring());
                }
            }
            std::sort(names.begin(), names.end(), [](const auto& a, const auto& b) {
                return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_LESS_THAN;
            });
        }
        const int resource = action == Action::Open ? IDD_OPEN_LEVEL : IDD_NAME_LEVEL;
        const auto result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(resource),
                                            owner, procedure, reinterpret_cast<LPARAM>(this));
        if (result == -1) throw std::runtime_error("Unable to open the level dialog.");
        return result == IDOK;
    }
};
}

void LevelDocument::updateTitle(HWND frame, const Camera& camera)
{
    const bool changed = !camera.sameView(saved);
    if (changed == modified) return;
    modified = changed;
    const auto name = file.empty() ? std::wstring(L"Untitled") : file.filename().wstring();
    SetWindowTextW(frame, (name + (modified ? L" *" : L"") + L" - Tykal Editor").c_str());
}

void LevelDocument::commit(HWND frame, const fs::path& path, const Camera& camera)
{
    file = path;
    saved = camera;
    modified = false;
    SetWindowTextW(frame, (file.filename().wstring() + L" - Tykal Editor").c_str());
}

bool LevelDocument::save(HWND frame, const Camera& camera, bool create)
{
    fs::path target = file;
    try {
        const bool first = create || target.empty();
        if (first) {
            LevelDialog dialog{create ? Action::New : Action::Save, levelsDirectory(), {}, {}};
            if (!dialog.run(frame)) return false;
            target = dialog.selected;
        }
        tykal::writeLevel(target, {camera.position(), camera.yawRadians(), camera.pitchRadians()},
                          first ? tykal::SaveMode::Create : tykal::SaveMode::Replace);
        commit(frame, target, camera);
        return true;
    } catch (const std::exception& error) {
        showError(frame, target, error);
        return false;
    }
}

bool LevelDocument::confirmChanges(HWND frame, const Camera& camera)
{
    if (camera.sameView(saved)) return true;
    const auto answer = MessageBoxW(frame, L"Save changes to the current level?", L"Tykal Editor",
                                    MB_YESNOCANCEL | MB_ICONQUESTION);
    return answer == IDNO || (answer == IDYES && save(frame, camera, false));
}

void LevelDocument::command(HWND frame, unsigned id, Camera& camera)
{
    if (id == IDM_FILE_SAVE) {
        save(frame, camera, false);
        return;
    }
    if (!confirmChanges(frame, camera)) return;
    if (id == IDM_FILE_NEW) {
        const Camera initial;
        if (save(frame, initial, true)) camera = initial;
        return;
    }
    fs::path target;
    try {
        LevelDialog dialog{Action::Open, levelsDirectory(), {}, {}};
        if (!dialog.run(frame)) return;
        target = dialog.selected;
        const auto level = tykal::readLevel(target);
        camera = Camera(level.editorEye, level.editorYaw, level.editorPitch);
        commit(frame, target, camera);
    } catch (const std::exception& error) {
        showError(frame, target, error);
    }
}
}
