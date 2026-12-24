# Importing passwords on macOS

This feature is part of this fork. [Build and run the macOS app](BuildInstructionsLadybird.md#macos) and check that **File → Import Passwords…** is available in a regular window before exporting anything. Ladybird is [alpha software](FAQ.md). Try a disposable test login first.

## Import logins

1. Open Apple Passwords and select a test login. Choose **File → Export Selected Password to File**. Apple also offers **Export All Passwords to File** for a full import.
2. Save the CSV in a private local folder outside the source tree and any synced folders. [Apple warns that anyone with access to the CSV can read the passwords](https://support.apple.com/guide/passwords/mchl35b12625/mac).
3. In Ladybird, choose **File → Import Passwords…**, select the CSV, and click **Import**. The summary counts new, duplicate, unsupported, and failed entries.
4. After checking the import, delete the CSV and remove it from the Trash.

The importer accepts UTF-8 CSV files up to 16 MiB with `URL`, `Username`, and `Password` columns. It imports HTTPS logins with a username and a single-line password. It ignores notes, verification codes, and other columns. Malformed CSV files are rejected before any writes.

The import creates a separate copy in your Mac keychain. It leaves Apple Passwords unchanged. Reimporting the same site and username leaves the first saved password in place. To remove or replace a copy, open Keychain Access, search for **Ladybird Passwords**, and remove the item for that site and account. You can then import the updated login.

## Fill a login

Right-click the password field, choose **Fill Saved Login…**, check the site, select the account, and click **Fill**. Authenticate with macOS. Ladybird fills the selected password field and, when it can identify one, the username field in the same form. Review the fields and submit the form yourself.

The site must match the saved HTTPS host and port exactly. For example, a login saved for `https://example.com` will not appear on `https://accounts.example.com`. Filling is unavailable in private windows, embedded frames, forms with a cross-origin action, and fields marked for new passwords, one-time codes, or disabled autocomplete.
