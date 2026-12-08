using System;
using System.Diagnostics;
using System.IO;
using System.Reflection;

namespace ProjectFuse
{
    // Shortcut target for the Start Menu / desktop. Starts the Electron launcher
    // that sits next to this exe, then gets out of the way.
    internal static class LauncherStub
    {
        private static int Main(string[] args)
        {
            var root = Path.GetDirectoryName(Assembly.GetExecutingAssembly().Location);
            var appDir = Path.Combine(root, "launcher");
            var electron = Path.Combine(appDir, @"node_modules\electron\dist\electron.exe");

            if (!File.Exists(electron))
            {
                Fail("The launcher files are missing.\n\nExpected:\n" + electron);
                return 1;
            }

            try
            {
                var info = new ProcessStartInfo(electron)
                {
                    // electron.exe <app folder>
                    Arguments = "\"" + appDir + "\"",
                    WorkingDirectory = appDir,
                    UseShellExecute = false,
                };

                Process.Start(info);
                return 0;
            }
            catch (Exception ex)
            {
                Fail("Could not start Project Fuse.\n\n" + ex.Message);
                return 1;
            }
        }

        private static void Fail(string message)
        {
            try
            {
                System.Windows.Forms.MessageBox.Show(
                    message,
                    "Project Fuse",
                    System.Windows.Forms.MessageBoxButtons.OK,
                    System.Windows.Forms.MessageBoxIcon.Error);
            }
            catch
            {
                /* no interactive session */
            }
        }
    }
}
