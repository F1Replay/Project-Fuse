using System;
using System.Diagnostics;
using System.IO;
using System.Text;

namespace ProjectFuse.Installer
{
    // Runs as SYSTEM from the MSI (deferred, no impersonation), which is what
    // editing the hosts file requires.
    //
    //   hosts-helper.exe install "<install folder>"   -> hosts entries + Defender exclusion
    //   hosts-helper.exe uninstall                    -> remove our hosts block
    internal static class HostsHelper
    {
        private static readonly string[] Domains =
        {
            "fortnite-public-service-prod11.ol.epicgames.com",
            "fortnitewaitingroom-public-service-prod.ol.epicgames.com",
            "fortnitecontent-website-prod07.ol.epicgames.com",
        };

        private const string Marker = "# Project Fuse";

        private static int Main(string[] args)
        {
            var command = args.Length > 0 ? args[0].ToLowerInvariant() : "install";

            try
            {
                if (command == "uninstall")
                {
                    RemoveEntries();
                    FlushDns();
                    return 0;
                }

                var installDir = args.Length > 1 ? args[1].Trim('"') : null;

                AddEntries();

                if (!string.IsNullOrEmpty(installDir))
                {
                    AddDefenderExclusion(installDir);
                }

                FlushDns();
                return 0;
            }
            catch (Exception ex)
            {
                Log("failed: " + ex);
                return 1;
            }
        }

        private static string HostsPath
        {
            get
            {
                return Path.Combine(
                    Environment.GetFolderPath(Environment.SpecialFolder.System),
                    @"drivers\etc\hosts");
            }
        }

        private static void AddEntries()
        {
            var existing = File.Exists(HostsPath) ? File.ReadAllText(HostsPath) : string.Empty;
            var addition = new StringBuilder();
            var changed = false;

            foreach (var domain in Domains)
            {
                if (existing.IndexOf(domain, StringComparison.OrdinalIgnoreCase) >= 0)
                {
                    continue;
                }

                if (!changed)
                {
                    addition.AppendLine();
                    addition.AppendLine(Marker);
                }

                addition.AppendLine("127.0.0.1\t" + domain);
                addition.AppendLine("::1\t\t" + domain);
                changed = true;
            }

            if (!changed)
            {
                Log("hosts already has the Fortnite entries");
                return;
            }

            File.AppendAllText(HostsPath, addition.ToString());
            Log("hosts entries added");
        }

        private static void RemoveEntries()
        {
            if (!File.Exists(HostsPath))
            {
                return;
            }

            var lines = File.ReadAllLines(HostsPath);
            var kept = new System.Collections.Generic.List<string>();
            var skipping = false;
            var removed = 0;

            foreach (var line in lines)
            {
                var trimmed = line.Trim();

                if (trimmed == Marker)
                {
                    skipping = true;
                    removed++;

                    // drop the blank line our block introduced
                    if (kept.Count > 0 && kept[kept.Count - 1].Trim().Length == 0)
                    {
                        kept.RemoveAt(kept.Count - 1);
                    }

                    continue;
                }

                if (skipping && IsOurEntry(trimmed))
                {
                    removed++;
                    continue;
                }

                skipping = false;
                kept.Add(line);
            }

            if (removed == 0)
            {
                return;
            }

            File.WriteAllText(HostsPath, string.Join(Environment.NewLine, kept) + Environment.NewLine);
            Log("hosts entries removed: " + removed);
        }

        private static bool IsOurEntry(string trimmed)
        {
            if (!trimmed.StartsWith("127.0.0.1") && !trimmed.StartsWith("::1"))
            {
                return false;
            }

            foreach (var domain in Domains)
            {
                if (trimmed.IndexOf(domain, StringComparison.OrdinalIgnoreCase) >= 0)
                {
                    return true;
                }
            }

            return false;
        }

        private static void AddDefenderExclusion(string path)
        {
            // Defender loves to quarantine the bypass DLL out of installed folders
            Run("powershell.exe",
                "-NoProfile -ExecutionPolicy Bypass -Command \"try { Add-MpPreference -ExclusionPath '" +
                path.Replace("'", "''") + "' -ErrorAction Stop; 'ok' } catch { 'fail: ' + $_.Exception.Message }\"");
        }

        private static void FlushDns()
        {
            Run("ipconfig.exe", "/flushdns");
        }

        private static void Run(string file, string arguments)
        {
            try
            {
                var info = new ProcessStartInfo(file, arguments)
                {
                    UseShellExecute = false,
                    CreateNoWindow = true,
                    RedirectStandardOutput = true,
                    RedirectStandardError = true,
                };

                using (var process = Process.Start(info))
                {
                    var output = process.StandardOutput.ReadToEnd() + process.StandardError.ReadToEnd();
                    process.WaitForExit(30000);
                    Log(file + ": " + output.Trim());
                }
            }
            catch (Exception ex)
            {
                Log(file + " failed: " + ex.Message);
            }
        }

        private static void Log(string message)
        {
            try
            {
                var logPath = Path.Combine(Path.GetTempPath(), "project-fuse-hosts.log");
                File.AppendAllText(logPath, DateTime.Now.ToString("s") + "  " + message + Environment.NewLine);
            }
            catch
            {
                /* logging is best effort */
            }
        }
    }
}
