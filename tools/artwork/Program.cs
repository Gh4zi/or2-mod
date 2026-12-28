using static Or2Icons;

// Run from the repository root on Windows.
using var icon = new Bitmap("assets/branding/icon.png");
using var bg = new Bitmap("assets/branding/bg.png");
Directory.SetCurrentDirectory("platforms");
void Png(Bitmap src, int w, int h, string path)
{
    using var image = Cover(src, w, h);
    SavePng(image, path);
}
using (var backdrop = Cover(bg, 3840, 2160))
    SaveBc7Dds(backdrop, "ps5/sce_sys/pic0.dds");
File.Copy("ps5/sce_sys/pic0.dds", "ps5/sce_sys/pic1.dds", true);
using (var overlay = new Bitmap(3840, 2160))
{
    SavePng(overlay, "ps5/sce_sys/pic2.png");
    SaveBc7Dds(overlay, "ps5/sce_sys/pic2.dds");
}
if (args.Contains("--background-only")) return;
Png(icon, 512, 512, "ps5/sce_sys/icon0.png");
Png(bg, 1920, 1080, "ps4/sce_sys/pic1.png");
File.Copy("ps4/sce_sys/pic1.png", "ps4/sce_sys/pic0.png", true);
using (var tile = Cover(icon, 256, 256))
    SaveJpeg(tile, "switch/icon.jpg", 92);
SaveIcns(icon, "mac/OutRun.icns");
const string assets = "xbox/package/Assets/";
Png(icon, 150, 150, assets + "Square150x150Logo.png");
Png(icon, 44, 44, assets + "Square44x44Logo.png");
Png(icon, 50, 50, assets + "StoreLogo.png");
Png(bg, 310, 150, assets + "Wide310x150Logo.png");
Png(bg, 620, 300, assets + "SplashScreen.png");
using var writer = new BinaryWriter(File.Create("windows/OutRun.ico"));
int[] sizes = [16, 24, 32, 48, 64, 128, 256];
writer.Write(0x10000);
writer.Write((ushort)sizes.Length);
var layers = new List<byte[]>();
int offset = 6 + 16 * sizes.Length;
foreach (int size in sizes)
{
    using var layer = Cover(icon, size, size);
    var data = PngBytes(layer);
    writer.Write((byte)size);
    writer.Write((byte)size);
    writer.Write((ushort)0);
    writer.Write((ushort)1);
    writer.Write((ushort)32);
    writer.Write(data.Length);
    writer.Write(offset);
    layers.Add(data);
    offset += data.Length;
}
foreach (var layer in layers) writer.Write(layer);
