// Pochettes locales du lecteur USB : décodage borné, image intégrée, image du dossier,
// chargeur asynchrone. Exigences couvertes : EF-COV-01 (étapes 1 et 2), ENF-16
#include "test_check.h"
#include "usb_library_support.h"

#include "usb/ui/local_cover.h"

#include <taglib/attachedpictureframe.h>
#include <taglib/flacfile.h>
#include <taglib/flacpicture.h>
#include <taglib/id3v2tag.h>
#include <taglib/mpegfile.h>

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#ifdef _MSC_VER
#pragma warning(push, 0)
#else
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include <stb_image_write.h>
#ifdef _MSC_VER
#pragma warning(pop)
#else
#pragma GCC diagnostic pop
#endif

#include <chrono>
#include <thread>

using namespace cdpusb;
using namespace usbtest;

namespace {

void append(void* context, void* data, int size) {
    auto* out = static_cast<std::vector<uint8_t>*>(context);
    const auto* bytes = static_cast<const uint8_t*>(data);
    out->insert(out->end(), bytes, bytes + size);
}

// Image unie de la couleur donnée
std::vector<uint8_t> png(int width, int height, uint8_t r, uint8_t g, uint8_t b) {
    std::vector<uint8_t> pixels(static_cast<size_t>(width) * height * 3);
    for (size_t i = 0; i < pixels.size(); i += 3) {
        pixels[i] = r;
        pixels[i + 1] = g;
        pixels[i + 2] = b;
    }
    std::vector<uint8_t> out;
    stbi_write_png_to_func(append, &out, width, height, 3, pixels.data(), width * 3);
    return out;
}

std::vector<uint8_t> jpeg(int width, int height, uint8_t r, uint8_t g, uint8_t b) {
    std::vector<uint8_t> pixels(static_cast<size_t>(width) * height * 3);
    for (size_t i = 0; i < pixels.size(); i += 3) {
        pixels[i] = r;
        pixels[i + 1] = g;
        pixels[i + 2] = b;
    }
    std::vector<uint8_t> out;
    stbi_write_jpg_to_func(append, &out, width, height, 3, pixels.data(), 90);
    return out;
}

void save(const fs::path& path, const std::vector<uint8_t>& bytes) {
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
}

bool near(uint8_t a, int b) { return std::abs(static_cast<int>(a) - b) <= 6; }

void testDecode() {
    // Réduction à 512 sans déformer ; les couleurs sont conservées
    std::shared_ptr<const CoverImage> image;
    const std::vector<uint8_t> big = png(1024, 600, 200, 40, 90);
    image = decodeCover(big.data(), big.size());
    CHECK(image && image->width == 512 && image->height == 300);
    CHECK(image && near(image->rgba[0], 200) && near(image->rgba[1], 40) && near(image->rgba[2], 90));
    CHECK(image && image->rgba.size() == 512u * 300 * 4 && image->rgba[3] == 255);

    // Petite image : taille conservée ; JPEG aussi
    const std::vector<uint8_t> small = png(64, 64, 10, 20, 30);
    image = decodeCover(small.data(), small.size());
    CHECK(image && image->width == 64 && image->height == 64);
    const std::vector<uint8_t> photo = jpeg(300, 300, 120, 120, 120);
    image = decodeCover(photo.data(), photo.size());
    CHECK(image && image->width == 300 && near(image->rgba[0], 120));

    // Contenu hostile : vide, texte, tronqué, dimensions démesurées
    CHECK(decodeCover(nullptr, 0) == nullptr);
    const std::string text = "ceci n'est pas une image";
    CHECK(decodeCover(reinterpret_cast<const uint8_t*>(text.data()), text.size()) == nullptr);
    std::vector<uint8_t> cut(big.begin(), big.begin() + static_cast<std::ptrdiff_t>(big.size() / 2));
    (void)decodeCover(cut.data(), cut.size());          // ne doit pas planter
    const std::vector<uint8_t> wide = png(9000, 2, 1, 2, 3);
    CHECK(decodeCover(wide.data(), wide.size()) == nullptr);
    const std::vector<uint8_t> tall = png(2, 9000, 1, 2, 3);
    CHECK(decodeCover(tall.data(), tall.size()) == nullptr);
    std::vector<uint8_t> huge(kMaxCoverBytes + 1, 0x89);
    CHECK(decodeCover(huge.data(), huge.size()) == nullptr);
}

void testFolderImage() {
    TempDir dir("cover-folder");
    CHECK(folderImage(dir.path()).empty());
    // Une image quelconque non carrée ne convient pas
    save(dir.path() / "panorama.jpg", jpeg(400, 100, 1, 1, 1));
    CHECK(folderImage(dir.path()).empty());
    // Image à peu près carrée : la plus grande
    save(dir.path() / "petite.png", png(40, 40, 1, 1, 1));
    save(dir.path() / "grande.png", png(200, 190, 9, 9, 9));
    CHECK(folderImage(dir.path()).filename() == "grande.png");
    // Les noms usuels priment, sans égard à la casse, dans l'ordre cover, folder, front, album
    save(dir.path() / "Front.JPG", jpeg(32, 32, 1, 1, 1));
    CHECK(folderImage(dir.path()).filename() == "Front.JPG");
    save(dir.path() / "FOLDER.png", png(32, 32, 1, 1, 1));
    CHECK(folderImage(dir.path()).filename() == "FOLDER.png");
    save(dir.path() / "Cover.jpeg", jpeg(32, 32, 1, 1, 1));
    CHECK(folderImage(dir.path()).filename() == "Cover.jpeg");
    // AlbumArt* passe après les autres noms
    TempDir art("cover-albumart");
    save(art.path() / "AlbumArt_{ABC}_Large.jpg", jpeg(32, 32, 1, 1, 1));
    save(art.path() / "album.png", png(32, 32, 1, 1, 1));
    CHECK(folderImage(art.path()).filename() == "album.png");
    fs::remove(art.path() / "album.png");
    CHECK(folderImage(art.path()).filename() == "AlbumArt_{ABC}_Large.jpg");
    // Un dossier absent : rien, sans exception
    CHECK(folderImage(dir.path() / "absent").empty());
}

void testEmbedded() {
    TempDir dir("cover-embedded");
    Tags tags;
    tags.title = "Un";
    CHECK(makeTrack(dir.path(), "a.mp3", "paliers_vbr.mp3", tags));
    CHECK(embeddedPicture(dir.path() / "a.mp3").empty());

    // ID3v2 : une image « Other », puis la couverture de face, qui prime
    {
        TagLib::MPEG::File file((dir.path() / "a.mp3").c_str());
        TagLib::ID3v2::Tag* tag = file.ID3v2Tag(true);
        const std::vector<uint8_t> other = png(32, 32, 255, 0, 0);
        const std::vector<uint8_t> front = png(48, 48, 0, 255, 0);
        const auto add = [&](const std::vector<uint8_t>& bytes, TagLib::ID3v2::AttachedPictureFrame::Type type) {
            auto* frame = new TagLib::ID3v2::AttachedPictureFrame;
            frame->setMimeType("image/png");
            frame->setType(type);
            frame->setPicture(TagLib::ByteVector(reinterpret_cast<const char*>(bytes.data()),
                                                 static_cast<unsigned>(bytes.size())));
            tag->addFrame(frame);
        };
        add(other, TagLib::ID3v2::AttachedPictureFrame::Other);
        add(front, TagLib::ID3v2::AttachedPictureFrame::FrontCover);
        CHECK(file.save());
    }
    const std::vector<uint8_t> bytes = embeddedPicture(dir.path() / "a.mp3");
    CHECK(!bytes.empty());
    auto image = decodeCover(bytes.data(), bytes.size());
    CHECK(image && image->width == 48 && near(image->rgba[1], 255) && near(image->rgba[0], 0));

    // FLAC : image du bloc de métadonnées
    CHECK(makeTrack(dir.path(), "b.flac", "hd.flac", tags));
    {
        TagLib::FLAC::File file((dir.path() / "b.flac").c_str());
        const std::vector<uint8_t> blue = png(40, 40, 0, 0, 255);
        auto* picture = new TagLib::FLAC::Picture;
        picture->setType(TagLib::FLAC::Picture::FrontCover);
        picture->setMimeType("image/png");
        picture->setData(TagLib::ByteVector(reinterpret_cast<const char*>(blue.data()),
                                            static_cast<unsigned>(blue.size())));
        file.addPicture(picture);
        CHECK(file.save());
    }
    image = nullptr;
    const std::vector<uint8_t> flacBytes = embeddedPicture(dir.path() / "b.flac");
    image = decodeCover(flacBytes.data(), flacBytes.size());
    CHECK(image && image->width == 40 && near(image->rgba[2], 255));

    // Fichier absent ou qui n'est pas de l'audio
    CHECK(embeddedPicture(dir.path() / "absent.mp3").empty());
    save(dir.path() / "faux.mp3", std::vector<uint8_t>(500, 0x42));
    CHECK(embeddedPicture(dir.path() / "faux.mp3").empty());
}

void testLocalCover() {
    TempDir dir("cover-local");
    Tags tags;
    tags.title = "Un";
    CHECK(makeTrack(dir.path(), "Artiste/Album/01.mp3", "paliers_vbr.mp3", tags));
    CHECK(loadLocalCover(dir.path() / "Artiste/Album/01.mp3") == nullptr);

    // Image du dossier
    save(dir.path() / "Artiste/Album/cover.png", png(100, 100, 50, 60, 70));
    auto image = loadLocalCover(dir.path() / "Artiste/Album/01.mp3");
    CHECK(image && image->width == 100 && near(image->rgba[0], 50));

    // L'image intégrée prime sur celle du dossier
    {
        TagLib::MPEG::File file((dir.path() / "Artiste/Album/01.mp3").c_str());
        const std::vector<uint8_t> bytes = png(20, 20, 250, 250, 0);
        auto* frame = new TagLib::ID3v2::AttachedPictureFrame;
        frame->setMimeType("image/png");
        frame->setType(TagLib::ID3v2::AttachedPictureFrame::FrontCover);
        frame->setPicture(TagLib::ByteVector(reinterpret_cast<const char*>(bytes.data()),
                                             static_cast<unsigned>(bytes.size())));
        file.ID3v2Tag(true)->addFrame(frame);
        CHECK(file.save());
    }
    image = loadLocalCover(dir.path() / "Artiste/Album/01.mp3");
    CHECK(image && image->width == 20 && near(image->rgba[0], 250));

    // Un dossier de disque : l'image de l'album est au-dessus
    CHECK(makeTrack(dir.path(), "Double/CD 1/01.mp3", "paliers_vbr.mp3", tags));
    CHECK(loadLocalCover(dir.path() / "Double/CD 1/01.mp3") == nullptr);
    save(dir.path() / "Double/folder.jpg", jpeg(80, 80, 30, 30, 200));
    image = loadLocalCover(dir.path() / "Double/CD 1/01.mp3");
    CHECK(image && image->width == 80 && near(image->rgba[2], 200));
    // L'image propre au disque prime
    save(dir.path() / "Double/CD 1/cover.png", png(90, 90, 5, 5, 5));
    image = loadLocalCover(dir.path() / "Double/CD 1/01.mp3");
    CHECK(image && image->width == 90);
}

// Seule la dernière demande compte ; un résultat est rendu une fois
void testLoader() {
    TempDir dir("cover-loader");
    save(dir.path() / "a/cover.png", png(30, 30, 1, 1, 1));
    save(dir.path() / "b/cover.png", png(50, 50, 2, 2, 2));
    CoverLoader loader;
    CHECK(!loader.take().has_value());
    loader.request(dir.path() / "a/01.mp3");
    loader.request(dir.path() / "b/01.mp3");
    std::optional<CoverLoader::Result> result;
    for (int i = 0; i < 500 && !(result = loader.take()); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(result && result->found && result->image->width == 50);
    CHECK(!loader.take().has_value());
    // Sans image : résultat « rien trouvé »
    loader.request(dir.path() / "vide/01.mp3");
    result.reset();
    for (int i = 0; i < 500 && !(result = loader.take()); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(result && !result->found && result->image == nullptr);
    // Destruction avec une demande en attente : sans attente ni plantage
    loader.request(dir.path() / "a/01.mp3");
}

} // namespace

int main() {
    testDecode();
    testFolderImage();
    testEmbedded();
    testLocalCover();
    testLoader();
    return TEST_RESULT();
}
