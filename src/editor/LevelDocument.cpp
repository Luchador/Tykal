#include "AssetPaths.h"
#include "LevelDocument.h"
#include "ModelFiles.h"
#include <shellapi.h>
#include "Resource.h"
#include "WinTheme.h"
#include "common/Level.h"

#include <algorithm>
#include <stdexcept>
#include <vector>
#include <uxtheme.h>

// LevelDocument connects the editor's File menu to the level on disk.
// Scene owns the live model instances and undo history. The functions in
// common/Level.cpp read and write the camera view and placements in a .lvl file.
namespace editor
{

// This alias lets us write fs::path in place of std::filesystem::path.
namespace fs = std::filesystem;

// The unnamed namespace keeps these dialog helpers local to this translation
// unit. The LevelDocument member definitions below still belong to editor.
namespace
{
enum class Action { Open, New, Save };

/**
 * New level creation dialog, or open existing level depending on the Action. A new instance is created each time it is needed.
 * One instance holds the state of one dialog. Start at run() to see how it opens.
 * Windows then calls procedure() as the user interacts with the controls. 
 */
struct LevelDialog
{
    Action action;
    fs::path directory;
    // Keep the complete list so deleting search text can bring back hidden rows.
    std::vector<std::wstring> names;
    // On acceptance, the caller reads the full path here.
    fs::path selected;

    // Open Level uses the edit box as a search field. Rebuild the visible list from the cached filenames each time the text changes.
    void filter(HWND dialog)
    {
        wchar_t query[256]{};
        GetDlgItemTextW(dialog, IDC_LEVEL_EDIT, query, 256);
        HWND list = GetDlgItem(dialog, IDC_LEVEL_LIST);

        // Pause painting while removing and reinserting rows to avoid flicker.
        SendMessageW(list, WM_SETREDRAW, FALSE, 0);
        SendMessageW(list, LB_RESETCONTENT, 0, 0);

        for (const auto& name : names) 
        {
            // *query is the first character. An empty query shows every name. Otherwise, a negative result means no case-insensitive substring match.
            if (*query && FindStringOrdinal(FIND_FROMSTART, name.c_str(), -1, query, -1, TRUE) < 0) 
            {
                continue;
            }

            SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
        }

        // Select the first match so Enter opens it. With zero matches the Open button is disabled and the status text explains why.
        const auto count = SendMessageW(list, LB_GETCOUNT, 0, 0);

        if (count > 0) 
        {
            SendMessageW(list, LB_SETCURSEL, 0, 0);
        }

        SendMessageW(list, WM_SETREDRAW, TRUE, 0);
        InvalidateRect(list, nullptr, TRUE);
        EnableWindow(GetDlgItem(dialog, IDOK), count > 0);
        std::wstring status = std::to_wstring(count) + (count == 1 ? L" level" : L" levels");

        if (names.empty()) 
        {
            status = L"No levels yet. Use File > New Level to create one.";
        }
        else if (!count) 
        {
            status = L"No matching levels.";
        }

        SetDlgItemTextW(dialog, IDC_LEVEL_STATUS, status.c_str());
    }

    /**
     * Both OK and a double-click arrive here. This only chooses a path.
     * LevelDocument handles the actual file operation after the dialog closes.
     */
    void accept(HWND dialog)
    {
        if (action == Action::Open) 
        {
            HWND list = GetDlgItem(dialog, IDC_LEVEL_LIST);

            // Filtering changes row numbers, so read the filename from the visible list instead of using its index in the original names vector.
            const auto index = SendMessageW(list, LB_GETCURSEL, 0, 0);

            if (index == LB_ERR) 
            {
                return;
            }

            const auto length = SendMessageW(list, LB_GETTEXTLEN, index, 0);

            if (length == LB_ERR) 
            {
                return;
            }

            // LB_GETTEXTLEN excludes the terminating null. Allow space for it
            // while Windows fills the buffer, then trim it from the string length.
            std::wstring name(length + 1, L'\0');
            SendMessageW(list, LB_GETTEXT, index, reinterpret_cast<LPARAM>(name.data()));
            name.resize(length);
            selected = directory / name;
        } 
        else 
        {
            wchar_t text[256]{};
            GetDlgItemTextW(dialog, IDC_LEVEL_EDIT, text, 256);

            // New and the first Save use the edit box for a filename.
            // levelFilename validates it and supplies .lvl. The / operator
            // joins the filename to the levels directory.
            selected = directory / tykal::levelFilename(text);

            if (fs::exists(selected)) 
            {
                throw std::runtime_error("That level already exists. Choose another name.");
            }
        }
    
        EndDialog(dialog, IDOK);
    }

    /** 
     * Windows needs a callback with no implicit C++ "this" parameter, so
     * procedure is static. Return TRUE for messages we handle and FALSE
     * when Windows should apply the default dialog behavior.
     */
    static INT_PTR CALLBACK procedure(HWND dialog, UINT msg, WPARAM wp, LPARAM lp)
    {
        /** 
         * During WM_INITDIALOG, lp holds the pointer that run() passed to
         * DialogBoxParamW. Store it in this window's DWLP_USER slot so later
         * messages can find the same LevelDialog even though lp has changed.
         */
        auto* state = reinterpret_cast<LevelDialog*>(GetWindowLongPtrW(dialog, DWLP_USER));

        if (msg == WM_INITDIALOG) 
        {
            state = reinterpret_cast<LevelDialog*>(lp);
            SetWindowLongPtrW(dialog, DWLP_USER, lp);
        }

        if (!state) 
        {
            return FALSE;
        }

        try 
        {
            if (msg == WM_INITDIALOG) 
            {
                WinTheme::styleDialog(dialog);
                SendDlgItemMessageW(dialog, IDC_LEVEL_EDIT, EM_SETLIMITTEXT, 255, 0);

                if (state->action == Action::Open) 
                {
                    state->filter(dialog);
                }

                // New and Save share a dialog layout. Only the labels differ.
                if (state->action == Action::Save) 
                {
                    SetWindowTextW(dialog, L"Save Level");
                    SetDlgItemTextW(dialog, IDOK, L"&Save");
                }

                return TRUE;
            }
            if (msg == WM_COMMAND) 
            {
                // For control notifications, the low 16 bits identify the control
                // and the high 16 bits describe the event, such as a double-click.
                const auto id = LOWORD(wp);

                if (id == IDCANCEL) 
                {
                    EndDialog(dialog, IDCANCEL);
                }
                else if (id == IDOK || (id == IDC_LEVEL_LIST && HIWORD(wp) == LBN_DBLCLK)) 
                {
                    state->accept(dialog);
                } 
                else if (id == IDC_LEVEL_EDIT && HIWORD(wp) == EN_CHANGE && state->action == Action::Open) 
                {
                    state->filter(dialog);
                } 
                else 
                {
                    return FALSE;
                }

                return TRUE;
            }

            return WinTheme::paintDialog(msg, wp, lp);

        } 
        catch (const std::exception& error) 
        {
            // Keep the dialog open so the user can correct an invalid name.
            // Handle the exception here before returning to Windows.
            showError(dialog, state->directory, error);
            SetFocus(GetDlgItem(dialog, IDC_LEVEL_EDIT));

            return TRUE;
        }
    }

    // Return true only if the user chose a path. Cancellation is normal,
    // whereas failure to create the dialog is reported as an exception.
    bool run(HWND owner)
    {
        if (action == Action::Open) 
        {
            // A fresh project may have no levels directory yet. Scan it once,
            // keeping regular .lvl files and skipping symbolic links.
            fs::create_directories(directory);

            for (const auto& item : fs::directory_iterator(directory)) 
            {
                if (_wcsicmp(item.path().extension().c_str(), L".lvl") == 0 && !item.is_symlink() && item.is_regular_file()) 
                {
                    names.push_back(item.path().filename().wstring());
                }
            }

            // CompareStringOrdinal returns a comparison code. std::sort needs a boolean that is true when the first name comes before the second.
            std::sort(names.begin(), names.end(), [](const auto& a, const auto& b) 
            {
                return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_LESS_THAN;
            });
        }

        const int resource = action == Action::Open ? IDD_OPEN_LEVEL : IDD_NAME_LEVEL;

        /**
         * This call is modal. It processes dialog messages before returning
         * to run(), so the caller's LevelDialog stays alive throughout the
         * callbacks. LPARAM carries its address to WM_INITDIALOG.
         */
        const auto result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(resource), owner, procedure, reinterpret_cast<LPARAM>(this));

        if (result == -1) 
        {
            throw std::runtime_error("Unable to open the level dialog.");
        }

        return result == IDOK;
    }
};
}

bool LevelDocument::moveModel(HWND frame, const fs::path& source, const fs::path& folder)
{
    try {
        const auto assets = assetsDirectory();
        const auto models = assets / "models";
        const auto from = source.lexically_relative(models);
        const auto to = (folder / source.filename()).lexically_relative(models);
        moveModelFile(assets, from, to);
        current.moveModel(from, to);
        return true;
    } catch (const std::exception& error) {
        showError(frame, source, error);
        return false;
    }
}

bool LevelDocument::deleteModel(HWND frame, const fs::path& source)
{
    try {
        const auto assets = assetsDirectory();
        const auto name = source.lexically_relative(assets / "models");
        const auto prompt = L"Delete this model file?\n\n" + source.wstring() +
            L"\n\nAny placements will be marked unavailable. Their transforms will be kept."
            L"\nThis file operation cannot be undone with Ctrl+Z.";
        if (MessageBoxW(frame, prompt.c_str(), L"Delete File", MB_YESNO | MB_DEFBUTTON2 |
                        MB_ICONWARNING) != IDYES) return false;

        // The shell expects a double-null-terminated list of absolute paths.
        auto path = checkedModelFile(assets, name).wstring();
        path.push_back(L'\0');
        SHFILEOPSTRUCTW operation{};
        operation.hwnd = frame;
        operation.wFunc = FO_DELETE;
        operation.pFrom = path.c_str();
        operation.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_WANTNUKEWARNING;
        const int result = SHFileOperationW(&operation);
        if (operation.fAnyOperationsAborted) return false;
        if (result != 0) throw std::runtime_error("Windows could not delete this model file.");
        current.forgetModel(name);
        return true;
    } catch (const std::exception& error) {
        showError(frame, source, error);
        return false;
    }
}

// The LevelDocument:: prefix defines a member declared in LevelDocument.h.
// After a viewport drop, Scene loads or reuses the mesh and records the
// placement for Undo. The caller selects the new outliner row on success.
bool LevelDocument::place(HWND frame, const fs::path& model, Vec3 position, const Camera& camera)
{
    try 
    {
        current.add(model, position, assetsDirectory() / "models");
        updateTitle(frame, camera);

        return true;
    } 
    catch (const std::exception& error) 
    {
        showError(frame, model, error);

        return false;
    }
}

// The editor also saves the camera view. Moving the camera can therefore
// add an asterisk even if no models have changed.
void LevelDocument::updateTitle(HWND frame, const Camera& camera)
{
    const bool changed = current.changed() || !camera.sameView(saved);

    // The main loop calls this frequently. Only rewrite the title when
    // the asterisk changes. commit() handles changes to the filename.
    if (changed == modified) 
    {
        return;
    }

    modified = changed;

    const auto name = file.empty() ? std::wstring(L"Untitled") : file.filename().wstring();

    SetWindowTextW(frame, (name + (modified ? L" *" : L"") + L" - Tykal Editor").c_str());
}

// After a successful open or save, remember what counts as unchanged.
// Scene marks its current undo position, while saved holds a camera copy.
// An ordinary save therefore keeps the existing undo history available.
void LevelDocument::commit(HWND frame, const fs::path& path, const Camera& camera)
{
    file = path;
    saved = camera;
    current.markSaved();
    modified = false;

    SetWindowTextW(frame, (file.filename().wstring() + L" - Tykal Editor").c_str());
}

// There are three paths through save(). New writes an empty level, the
// first Save writes the untitled scene, and later saves replace its file.
bool LevelDocument::save(HWND frame, const Camera& camera, bool create)
{
    fs::path target = file;
    try 
    {
        // Both New and saving an untitled scene need a fresh filename.
        // Only New sets create to true, even if a different level is open.
        const bool first = create || target.empty();
        if (first) 
        {
            LevelDialog dialog{create ? Action::New : Action::Save, assetsDirectory() / "levels", {}, {}};

            if (!dialog.run(frame)) 
            {
                return false;
            }

            target = dialog.selected;
        }

        // Build the data to write. A placement stores a model filename and
        // transform. The mesh itself stays in assets/models.
        tykal::Level level{camera.position(), camera.yawRadians(), camera.pitchRadians()};

        if (!create) 
        {
            level.lights = current.lights();
            level.models = current.instances();
            for (const auto& object : current.geometry()) level.geometry.push_back(object.primitive);
        }

        tykal::writeLevel(target, level, first ? tykal::SaveMode::Create : tykal::SaveMode::Replace);

        // Wait until the write succeeds before clearing the previous scene
        // and its undo history. A cancelled or failed New leaves them intact.
        if (create) 
        {
            current = Scene{};
        }

        commit(frame, target, camera);

        return true;
    } 
    catch (const std::exception& error) 
    {
        showError(frame, target, error);
        return false;
    }
}

// New, Open and Close use this check before leaving the current level.
// Check the scene and camera directly in case the title has yet to refresh.
bool LevelDocument::confirmChanges(HWND frame, const Camera& camera)
{
    if (!current.changed() && camera.sameView(saved)) 
    {
        return true;
    }

    const auto answer = MessageBoxW(frame, L"Save changes to the current level?", L"Tykal Editor", MB_YESNOCANCEL | MB_ICONQUESTION);

    // No allows the pending action to continue without saving. The &&
    // operator calls save() only for Yes. Cancel or a failed save stops it.
    return answer == IDNO || (answer == IDYES && save(frame, camera, false));
}

// The Properties panel and the gizmos both use this path. Scene groups
// the updates between beginDrag() and endDrag() into one undoable edit.
bool LevelDocument::setTransform(int index, const tykal::ObjectTransform& values)
{
    return current.setTransform(index, values);
}

// The index identifies a placement. Deleting it leaves the .glb file
// available to other placements and levels.
bool LevelDocument::erase(HWND frame, int index, const Camera& camera)
{
    if (!current.erase(index)) 
    {
        return false;
    }

    updateTitle(frame, camera);

    return true;
}

// main.cpp sends only Save, New and Open here. The return value tells
// the caller whether to rebuild the Scene Outliner for a replacement scene.
// A successful Save returns false because the same scene remains open.
bool LevelDocument::command(HWND frame, unsigned id, Camera& camera)
{
    if (id == IDM_FILE_SAVE) 
    {
        save(frame, camera, false);
        return false;
    }

    if (!confirmChanges(frame, camera)) 
    {
        return false;
    }

    if (id == IDM_FILE_NEW) 
    {
        // Write the default view first. Switch the live camera only if the
        // user completes New and the new file was written successfully.
        const Camera initial;
    
        if (!save(frame, initial, true)) 
        {
            return false;
        }

        camera = initial;

        return true;
    }
    // The remaining command is Open. Keep the path in scope for the error
    // message if reading the selected level fails.
    fs::path target;

    try 
    {
        LevelDialog dialog{Action::Open, assetsDirectory() / "levels", {}, {}};

        if (!dialog.run(frame)) 
        {
            return false;
        }

        target = dialog.selected;
        auto level = tykal::readLevel(target);

        // Transfer the placement list into Scene without copying the vector.
        // The camera fields remain available because only the object lists moved.
        // Scene resolves the filenames relative to assets/models.
        current.load(assetsDirectory() / "models", std::move(level.models), std::move(level.geometry),
                     std::move(level.lights));
        camera = Camera(level.editorEye, level.editorYaw, level.editorPitch);
        commit(frame, target, camera);

        return true;
    } 
    catch (const std::exception& error) 
    {
        showError(frame, target, error);
        return false;
    }
}
}
