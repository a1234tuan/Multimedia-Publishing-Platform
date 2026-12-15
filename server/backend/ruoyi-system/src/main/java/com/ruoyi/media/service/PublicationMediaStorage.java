package com.ruoyi.media.service;

import java.io.IOException;
import java.io.InputStream;
import java.nio.file.Files;
import java.nio.file.LinkOption;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.util.Locale;
import java.util.UUID;
import java.util.function.Consumer;
import javax.imageio.ImageIO;
import javax.imageio.ImageReader;
import javax.imageio.stream.ImageInputStream;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import org.springframework.beans.factory.annotation.Value;
import org.springframework.stereotype.Component;
import org.springframework.web.multipart.MultipartFile;
import com.ruoyi.common.exception.ServiceException;
import com.ruoyi.media.domain.MediaAsset;

@Component
public class PublicationMediaStorage
{
    private static final Logger log = LoggerFactory.getLogger(PublicationMediaStorage.class);
    private static final long MAX_IMAGE_BYTES = 8L * 1024 * 1024;
    private static final long MAX_VIDEO_BYTES = 100L * 1024 * 1024;
    private static final long MAX_PIXELS = 16_000_000;
    private static final int MAX_EDGE = 8192;

    private final Path root;
    private final Mp4Probe videoProbe;

    public PublicationMediaStorage(@Value("${media.storage.root:./.local/media}") String directory, Mp4Probe videoProbe)
    {
        this.root = Path.of(directory).toAbsolutePath().normalize();
        this.videoProbe = videoProbe;
    }

    public MediaAsset storeImage(MultipartFile file)
    {
        if (file.isEmpty() || file.getSize() > MAX_IMAGE_BYTES)
        {
            throw new ServiceException("请选择不超过 8 MiB 的图片", 400);
        }

        String format = expectedFormat(fileName(file));
        return store(file, "image/" + format, path -> validateImage(path, format));
    }

    public MediaAsset storeVideo(MultipartFile file)
    {
        if (file.isEmpty() || file.getSize() > MAX_VIDEO_BYTES || !fileName(file).endsWith(".mp4"))
        {
            throw new ServiceException("请选择不超过 100 MiB 的 MP4 视频", 400);
        }
        return store(file, "video/mp4", videoProbe::validate);
    }

    private MediaAsset store(MultipartFile file, String contentType, Consumer<Path> validator)
    {
        UUID id = UUID.randomUUID();
        Path temporary = null;
        try
        {
            Files.createDirectories(root);
            temporary = Files.createTempFile(root, "upload-", ".part");
            long size;
            try (InputStream stream = file.getInputStream())
            {
                size = Files.copy(stream, temporary, StandardCopyOption.REPLACE_EXISTING);
            }
            validator.accept(temporary);
            Files.move(temporary, pathTo(id), StandardCopyOption.ATOMIC_MOVE);
            return new MediaAsset(id.toString(), contentType, size);
        }
        catch (IOException e)
        {
            log.error("媒体文件保存失败", e);
            throw new ServiceException("文件保存失败，请稍后重试");
        }
        finally
        {
            if (temporary != null)
            {
                deleteQuietly(temporary);
            }
        }
    }

    public Path pathTo(UUID id)
    {
        return root.resolve(id.toString() + ".bin");
    }

    public boolean isReadable(UUID id)
    {
        Path path = pathTo(id);
        return Files.isRegularFile(path, LinkOption.NOFOLLOW_LINKS) && Files.isReadable(path);
    }

    public void remove(UUID id)
    {
        deleteQuietly(pathTo(id));
    }

    private static String fileName(MultipartFile file)
    {
        String name = file.getOriginalFilename();
        return name == null ? "" : name.toLowerCase(Locale.ROOT);
    }

    private String expectedFormat(String name)
    {
        if (name.endsWith(".png"))
        {
            return "png";
        }
        if (name.endsWith(".jpg") || name.endsWith(".jpeg"))
        {
            return "jpeg";
        }
        throw new ServiceException("请选择 PNG 或 JPEG 图片", 400);
    }

    private void validateImage(Path path, String expectedFormat)
    {
        try (ImageInputStream input = ImageIO.createImageInputStream(path.toFile()))
        {
            var readers = ImageIO.getImageReaders(input);
            if (!readers.hasNext())
            {
                throw new ServiceException("图片内容无法识别", 400);
            }
            ImageReader reader = readers.next();
            try
            {
                if (!expectedFormat.equalsIgnoreCase(reader.getFormatName()))
                {
                    throw new ServiceException("图片内容与后缀不匹配，请使用 PNG 或 JPEG 图片", 400);
                }
                reader.setInput(input, true, true);
                int width = reader.getWidth(0);
                int height = reader.getHeight(0);
                if (width < 1 || height < 1 || width > MAX_EDGE || height > MAX_EDGE
                        || (long) width * height > MAX_PIXELS)
                {
                    throw new ServiceException("图片尺寸过大，请将长边缩小到 8192 像素以内，总像素低于 1600 万", 400);
                }
                reader.read(0);
            }
            finally
            {
                reader.dispose();
            }
        }
        catch (IOException | IllegalArgumentException e)
        {
            throw new ServiceException("图片无法解码，请检查文件是否完整", 400);
        }
    }

    private void deleteQuietly(Path path)
    {
        try
        {
            Files.deleteIfExists(path);
        }
        catch (IOException e)
        {
            log.warn("无法清理媒体文件 {}", path, e);
        }
    }
}
