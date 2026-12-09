using System;
using System.Diagnostics;
using System.IO;
using System.Windows.Forms;

namespace ProjectFuse
{
    // Dedicated-server / join wrappers.
    //
    //   FuseServer.exe  -> custom_injector.py --mode server   (headless host only)
    //   FuseClient.exe  -> custom_injector.py --mode client    (visible game only)
    //
    // Both live next to custom_injector.py and runtime\python\python.exe.
    // /dry prints the resolved command line and exits without touching anything.
    internal static class InjectorStub
    {
        private static int Main(string[] args)
        {
            var root = Path.GetDirectoryName(System.Reflection.Assembly.GetExecutingAssembly().Location);
            var name = Path.GetFileNameWithoutExtension(System.Reflection.Assembly.GetExecutingAssembly().Location);
            var mode = name.ToLowerInvariant().Contains("client") ? "client" : "server";

            var injector = Path.Combine(root, "custom_injector.py");

            if (!File.Exists(injector))
            {
                Fail("custom_injector.py is missing next to this exe.\n\n" + injector);
                return 1;
            }

            var python = Path.Combine(root, @"runtime\python\python.exe");

            if (!File.Exists(python))
            {
                python = "python";
            }

            var arguments = "\"custom_injector.py\" --mode " + mode;
            var dry = Array.Exists(args, a => a.Equals("/dry", StringComparison.OrdinalIgnoreCase));

            if (dry)
            {
                var line = python + " " + arguments + "   (cwd " + root + ")";
                var logPath = Path.Combine(root, "logs", "fuse-wrapper.log");
                Directory.CreateDirectory(Path.GetDirectoryName(logPath));
                File.WriteAllText(logPath, line + Environment.NewLine);
                Console.WriteLine(line);
                return 0;
            }

            try
            {
                var info = new ProcessStartInfo(python, arguments)
                {
                    WorkingDirectory = root,
                    UseShellExecute = false,
                    CreateNoWindow = true,
                };

                using (var process = Process.Start(info))
                {
                    // stay attached so closing this window / taskkill stops the session
                    process.WaitForExit();
                    return process.ExitCode;
                }
            }
            catch (Exception ex)
            {
                Fail("Could not start the " + mode + " session.\n\n" + ex.Message);
                return 1;
            }
        }

        private static void Fail(string message)
        {
            try
            {
                MessageBox.Show(message, "Project Fuse", MessageBoxButtons.OK, MessageBoxIcon.Error);
            }
            catch
            {
                /* not interactive */
            }
        }
    }
}
