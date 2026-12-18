// Windows ships the PDF decoder and the .NET Framework WinRT projection.
// Run outside the UI process, in an empty per-preview working directory.
using System;
using System.IO;
using System.Threading;
using Windows.Foundation;
using Windows.Data.Pdf;
using Windows.Graphics.Imaging;
using Windows.Storage;
using Windows.Storage.Streams;

internal static class PdfPreview
{
    [MTAThread]
    private static int Main(string[] args)
    {
        if (args.Length != 1) return 1;
        try { return Render(Path.GetFullPath(args[0])); }
        catch (Exception) { return 2; } // The caller can still show extracted text.
    }

    // This short-lived worker has its own MTA thread. Use the OS metadata
    // directly so building it does not require an additional Windows SDK.
    private static T Wait<T>(IAsyncOperation<T> operation)
    {
        while (operation.Status == AsyncStatus.Started) Thread.Sleep(5);
        return operation.GetResults();
    }

    private static int Render(string path)
    {
        var file = Wait(StorageFile.GetFileFromPathAsync(path));
        var document = Wait(PdfDocument.LoadFromFileAsync(file));
        if (document.PageCount == 0 || document.PageCount > 32) return 3;

        for (uint i = 0; i < document.PageCount; ++i)
        {
            using (var page = document.GetPage(i))
            using (var stream = new InMemoryRandomAccessStream())
            {
                var size = page.Size;
                if (size.Width <= 0 || size.Height <= 0) return 4;
                double scale = Math.Min(2, Math.Min(2200 / size.Width, 3000 / size.Height));
                var options = new PdfPageRenderOptions {
                    DestinationWidth = (uint)Math.Max(1, Math.Round(size.Width * scale)),
                    DestinationHeight = (uint)Math.Max(1, Math.Round(size.Height * scale)),
                    BitmapEncoderId = BitmapEncoder.PngEncoderId
                };
                var render = page.RenderToStreamAsync(stream, options);
                while (render.Status == AsyncStatus.Started) Thread.Sleep(5);
                render.GetResults();
                if (stream.Size == 0 || stream.Size > 32 * 1024 * 1024) return 5;
                uint count = (uint)stream.Size;
                stream.Seek(0);
                using (var reader = new DataReader(stream))
                {
                    if (Wait<uint>(reader.LoadAsync(count)) != count) return 6;
                    var bytes = new byte[count];
                    reader.ReadBytes(bytes);
                    using (var output = File.Open("page-" + (i + 1).ToString("D4") + ".png", FileMode.CreateNew))
                        output.Write(bytes, 0, bytes.Length);
                }
            }
        }
        return 0;
    }
}
