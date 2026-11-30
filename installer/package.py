"""Create the per-user Windows MSI from an explicit native runtime payload."""

from pathlib import Path
import msilib
from msilib import schema, sequence
import struct
import sys
import tempfile
from uuid import UUID, uuid5


VERSION = "1.4.2"
PRODUCT_FAMILY = UUID("f8989b06-f6d7-49ce-86ec-faa9d928491c")
INSTALL_REGISTRY_KEY = r"Software\GreenC\OccupationInstaller"
RUNTIME = {
    ".": ("occupation.exe", "WebView2Loader.dll"),
    "calls": ("index.html", "calls.css", "calls.js", "directory.js"),
}
EDITOR = ("editor.exe", "editor-visualize.dll", "assets.zip")


def installer_id(name):
    return "{" + str(uuid5(PRODUCT_FAMILY, name)).upper() + "}"


def require_native_x64(path):
    data = path.read_bytes()
    try:
        header, = struct.unpack_from("<I", data, 0x3C)
        machine, = struct.unpack_from("<H", data, header + 4)
        optional, = struct.unpack_from("<H", data, header + 24)
        clr_rva, clr_size = struct.unpack_from("<II", data, header + 24 + 112 + 14 * 8)
    except struct.error as error:
        raise ValueError(f"Invalid Windows binary: {path}") from error

    if (data[:2] != b"MZ" or data[header:header + 4] != b"PE\0\0"
            or machine != 0x8664 or optional != 0x20B or clr_rva or clr_size):
        raise ValueError(f"Expected a native x64 Windows binary: {path}")


def payload(bin_dir):
    files = RUNTIME.copy()
    if (bin_dir / "editor").exists():
        files["editor"] = EDITOR

    for folder, names in files.items():
        for name in names:
            path = bin_dir / folder / name
            if not path.is_file():
                raise FileNotFoundError(path)
            if path.suffix in (".exe", ".dll"):
                require_native_x64(path)

    return files


def install_component(directory, feature, name):
    key_id = f"{name}Present"
    msilib.add_data(directory.db, "Component",
                    [(name, installer_id(name), directory.logical, 256 | 4, None, key_id)])
    msilib.add_data(directory.db, "FeatureComponents", [(feature.id, name)])
    msilib.add_data(directory.db, "Registry",
                    [(key_id, 1, INSTALL_REGISTRY_KEY, name, "#1", name)])
    directory.component = name


def configure_upgrade(db):
    upgrade_code = installer_id("upgrade")
    msilib.add_data(db, "Property", [
        ("UpgradeCode", upgrade_code),
        ("SecureCustomProperties", "OCCUPATIONPREVIOUS;OCCUPATIONNEWER"),
    ])
    msilib.add_data(db, "Upgrade", [
        (upgrade_code, None, VERSION, None, 0, None, "OCCUPATIONPREVIOUS"),
        (upgrade_code, VERSION, None, None, 2, None, "OCCUPATIONNEWER"),
    ])
    msilib.add_data(db, "LaunchCondition", [
        ("NOT OCCUPATIONNEWER", "A newer version of Occupation is already installed."),
    ])

    # The 1.4.0 MSI had no UpgradeCode. Detect its per-user component marker
    # and pass that product code to Windows Installer's normal upgrade action.
    msilib.add_data(db, "AppSearch", [("LegacyOccupation", "LegacyOccupationMarker")])
    msilib.add_data(db, "RegLocator", [
        ("LegacyOccupationMarker", 1, INSTALL_REGISTRY_KEY, "INSTALLDIRFiles", 18),
    ])
    msilib.add_data(db, "CustomAction", [
        ("FindOccupation140", 51, "OCCUPATIONPREVIOUS", installer_id("1.4.0")),
    ])
    db.OpenView(
        "UPDATE `InstallExecuteSequence` SET `Sequence` = 1501 WHERE `Action` = 'RemoveExistingProducts'"
    ).Execute(None)
    # Search in both sequences because silent installs skip the UI sequence.
    # Find related products before evaluating the package's launch conditions.
    for table in ("InstallUISequence", "InstallExecuteSequence"):
        msilib.add_data(db, table, [
            ("FindOccupation140",
             'NOT Installed AND NOT OCCUPATIONPREVIOUS AND NOT OCCUPATIONNEWER AND LegacyOccupation = "#1"',
             410),
        ])
        db.OpenView(
            f"UPDATE `{table}` SET `Sequence` = 201 WHERE `Action` = 'LaunchConditions'"
        ).Execute(None)


def configure_launch(db, executable_id):
    # Type 18 starts the installed EXE. The asynchronous option lets setup exit
    # while Occupation runs under the interactive user's session.
    msilib.add_data(db, "CustomAction", [
        ("LaunchOccupation", 18 | 192, executable_id, None),
    ])
    db.OpenView("DELETE FROM `InstallUISequence` WHERE `Sequence` < 0").Execute(None)
    msilib.add_data(db, "InstallUISequence", [
        ("LaunchOccupation", "UILevel >= 4 AND NOT Installed AND NOT REMOVE", 1310),
    ])


def package(bin_dir, output):
    if not msilib.AMD64:
        raise RuntimeError("Packaging requires x64 Python 3.12")

    files = payload(bin_dir)
    tempfile.tempdir = str(output.parent)
    db = msilib.init_database(str(output), schema, "Occupation Native",
                              installer_id(VERSION), VERSION, "GreenC")
    summary = db.GetSummaryInformation(2)
    summary.SetProperty(msilib.PID_WORDCOUNT, 2 | 8)  # Embedded CAB, per-user privileges.
    summary.SetProperty(msilib.PID_PAGECOUNT, 500)
    summary.Persist()
    msilib.add_tables(db, sequence)
    msilib.add_data(db, "Property", [("ARPNOMODIFY", "1")])
    configure_upgrade(db)

    cab = msilib.CAB("occupation.cab")
    target = msilib.Directory(db, cab, None, str(bin_dir), "TARGETDIR", "SourceDir", 0)
    local = msilib.Directory(db, cab, target, "", "LocalAppDataFolder", ".", 0)
    programs = msilib.Directory(db, cab, local, "", "UserPrograms", "Programs", 0)
    app = msilib.Directory(db, cab, programs, "", "INSTALLDIR", "OCCUP~1|Occupation", 0)
    menu = msilib.Directory(db, cab, target, "", "ProgramMenuFolder", ".", 0)
    feature = msilib.Feature(db, "Occupation", "Occupation", "Occupation desktop", 1,
                             directory=app.logical)
    executable_id = None
    for folder, names in files.items():
        directory = app
        if folder != ".":
            directory = msilib.Directory(db, cab, app, folder, folder.capitalize(), folder, 0)
        install_component(directory, feature, directory.logical + "Files")
        for name in names:
            file_id = directory.add_file(name)
            if folder == "." and name == "occupation.exe":
                executable_id = file_id

    configure_launch(db, executable_id)
    install_component(menu, feature, "OccupationShortcut")
    msilib.add_data(db, "Shortcut", [
        ("OccupationShortcut", menu.logical, "OCCUP~1|Occupation", "OccupationShortcut",
         "[INSTALLDIR]occupation.exe", None, "Open Occupation", None, None, None, None,
         app.logical),
    ])
    cab.commit(db)
    db.Commit()


if __name__ == "__main__":
    package(*(Path(arg).resolve() for arg in sys.argv[1:]))
