#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

// XSEmu Reloaded: the cloud folders the Saves page can offer as the place for the saves' copies
// (AppSettings::saveCloudFolder). Read only from this PC, with no network: nothing here asks a service.
//
// Google Drive for desktop shows the player's own drive in one of two ways:
//  - streaming: a drive letter labelled "Google Drive" holding "My Drive" (named in the account's
//    language: "Mi unidad", "Meine Ablage", "Mon Drive"...) beside "Shared drives";
//  - mirroring: a folder of the player's choosing, named in HKCU\Software\Google\DriveFS's
//    PerAccountPreferences (a JSON text with each account's mount_point_path and mirror_path).
namespace CloudFolders {

// The folder the saves' copies go into inside a cloud drive's own folder: "<My Drive>/XSEmu Reloaded".
QString proposedIn(const QString& drive);

// "My Drive" inside the root of a Google Drive volume: a folder with one of its known names, else the
// one folder there that is neither hidden (".shortcut-targets-by-id") nor a known shared or other
// computers folder. Empty when there is none, or more than one could be it.
QString myDriveIn(const QString& volumeRoot);

// The folders DriveFS's PerAccountPreferences names, in order: each account's mirror_path (a folder)
// and its mount_point_path (a drive letter, "G", or a folder), as given; the caller checks them.
QStringList preferencePaths(const QByteArray& json);

// Google Drive's "My Drive" on this PC, or empty. The volumes labelled "Google Drive" first, then
// DriveFS's preferences; only fixed drives are asked, so nothing waits on a disc or a network share.
// XSEMU_TEST_GOOGLE_DRIVE, when set, stands for the whole search: the root of a volume (or a
// mirrored folder) to look in, or empty for none.
QString googleDrive();

} // namespace CloudFolders
