package com.ruoyi.web.controller.media;

import jakarta.validation.Valid;
import jakarta.validation.constraints.NotBlank;
import jakarta.validation.constraints.NotNull;
import jakarta.validation.constraints.Positive;
import jakarta.validation.constraints.Size;
import org.springframework.http.MediaType;
import org.springframework.security.access.prepost.PreAuthorize;
import org.springframework.web.bind.annotation.GetMapping;
import org.springframework.web.bind.annotation.ModelAttribute;
import org.springframework.web.bind.annotation.PathVariable;
import org.springframework.web.bind.annotation.PostMapping;
import org.springframework.web.bind.annotation.PutMapping;
import org.springframework.web.bind.annotation.RequestBody;
import org.springframework.web.bind.annotation.RequestMapping;
import org.springframework.web.bind.annotation.RestController;
import org.springframework.web.multipart.MultipartFile;
import com.ruoyi.common.annotation.Log;
import com.ruoyi.common.core.controller.BaseController;
import com.ruoyi.common.core.domain.AjaxResult;
import com.ruoyi.common.core.page.TableDataInfo;
import com.ruoyi.common.enums.BusinessType;
import com.ruoyi.media.service.PublicationService;

@RestController
@RequestMapping("/media/publication")
public class PublicationController extends BaseController
{
    private final PublicationService publications;

    public PublicationController(PublicationService publications)
    {
        this.publications = publications;
    }

    @GetMapping("/list")
    @PreAuthorize("@ss.hasPermi('media:publication:list')")
    public TableDataInfo list()
    {
        startPage();
        return getDataTable(publications.listManaged());
    }

    @PostMapping
    @PreAuthorize("@ss.hasPermi('media:publication:add')")
    @Log(title = "文字通知", businessType = BusinessType.INSERT, isSaveRequestData = false)
    public AjaxResult add(@Valid @RequestBody NewDraft request)
    {
        publications.saveDraft(request.title(), request.content(), getUsername(), request.targetTerminalId());
        return success();
    }

    @PutMapping("/{id}")
    @PreAuthorize("@ss.hasPermi('media:publication:edit')")
    @Log(title = "编辑文字通知", businessType = BusinessType.UPDATE, isSaveRequestData = false)
    public AjaxResult edit(@PathVariable long id, @Valid @RequestBody EditText request)
    {
        publications.editText(id, request.expectedVersion(), request.title(), request.content(),
            request.targetTerminalId());
        return success();
    }

    @PostMapping(value = "/images", consumes = MediaType.MULTIPART_FORM_DATA_VALUE)
    @PreAuthorize("@ss.hasPermi('media:publication:add') and @ss.hasPermi('media:publication:upload')")
    @Log(title = "图片通知", businessType = BusinessType.INSERT, isSaveRequestData = false)
    public AjaxResult addImage(@Valid @ModelAttribute MediaDraft request)
    {
        publications.saveMediaDraft(request.title(), caption(request.content()), getUsername(),
            request.file(), "image", request.targetTerminalId());
        return success();
    }

    @PostMapping(value = "/videos", consumes = MediaType.MULTIPART_FORM_DATA_VALUE)
    @PreAuthorize("@ss.hasPermi('media:publication:add') and @ss.hasPermi('media:publication:upload')")
    @Log(title = "视频通知", businessType = BusinessType.INSERT, isSaveRequestData = false)
    public AjaxResult addVideo(@Valid @ModelAttribute MediaDraft request)
    {
        publications.saveMediaDraft(request.title(), caption(request.content()), getUsername(),
            request.file(), "video", request.targetTerminalId());
        return success();
    }

    @PostMapping("/live")
    @PreAuthorize("@ss.hasPermi('media:publication:add')")
    @Log(title = "手机直播", businessType = BusinessType.INSERT, isSaveRequestData = false)
    public AjaxResult addLive(@Valid @RequestBody LiveDraft request)
    {
        publications.saveLiveDraft(request.title(), caption(request.content()), getUsername(),
            request.targetTerminalId());
        return success();
    }

    @PutMapping("/{id}/live")
    @PreAuthorize("@ss.hasPermi('media:publication:edit')")
    @Log(title = "编辑手机直播", businessType = BusinessType.UPDATE, isSaveRequestData = false)
    public AjaxResult editLive(@PathVariable long id, @Valid @RequestBody EditMedia request)
    {
        publications.editMedia(id, request.expectedVersion(), request.title(), caption(request.content()),
            "live", request.targetTerminalId());
        return success();
    }

    @PutMapping("/{id}/image")
    @PreAuthorize("@ss.hasPermi('media:publication:edit')")
    @Log(title = "编辑图片通知", businessType = BusinessType.UPDATE, isSaveRequestData = false)
    public AjaxResult editImage(@PathVariable long id, @Valid @RequestBody EditMedia request)
    {
        publications.editMedia(id, request.expectedVersion(), request.title(), caption(request.content()),
            "image", request.targetTerminalId());
        return success();
    }

    @PutMapping("/{id}/video")
    @PreAuthorize("@ss.hasPermi('media:publication:edit')")
    @Log(title = "编辑视频通知", businessType = BusinessType.UPDATE, isSaveRequestData = false)
    public AjaxResult editVideo(@PathVariable long id, @Valid @RequestBody EditMedia request)
    {
        publications.editMedia(id, request.expectedVersion(), request.title(), caption(request.content()),
            "video", request.targetTerminalId());
        return success();
    }

    @PostMapping("/{id}/publish")
    @PreAuthorize("@ss.hasPermi('media:publication:publish')")
    @Log(title = "发布通知", businessType = BusinessType.UPDATE)
    public AjaxResult publish(@PathVariable long id, @Valid @RequestBody ChangeState request)
    {
        publications.publish(id, request.expectedVersion());
        return success();
    }

    @PostMapping("/{id}/withdraw")
    @PreAuthorize("@ss.hasPermi('media:publication:withdraw')")
    @Log(title = "撤销通知", businessType = BusinessType.UPDATE)
    public AjaxResult withdraw(@PathVariable long id, @Valid @RequestBody ChangeState request)
    {
        publications.withdraw(id, request.expectedVersion());
        return success();
    }

    public record NewDraft(
        @NotBlank(message = "请输入通知标题") @Size(max = 120, message = "标题最多 120 字") String title,
        @NotBlank(message = "请输入通知正文") @Size(max = 10000, message = "正文最多 10000 字") String content,
        @Size(max = 64, message = "目标终端编号无效") String targetTerminalId)
    {
    }

    public record EditText(
        @NotBlank(message = "请输入通知标题") @Size(max = 120, message = "标题最多 120 字") String title,
        @NotBlank(message = "请输入通知正文") @Size(max = 10000, message = "正文最多 10000 字") String content,
        @NotNull(message = "缺少通知版本") @Positive(message = "通知版本无效") Integer expectedVersion,
        @Size(max = 64, message = "目标终端编号无效") String targetTerminalId)
    {
    }

    public record ChangeState(
        @NotNull(message = "缺少通知版本") @Positive(message = "通知版本无效") Integer expectedVersion)
    {
    }

    public record MediaDraft(
        @NotBlank(message = "请输入通知标题") @Size(max = 120, message = "标题最多 120 字") String title,
        @Size(max = 10000, message = "说明最多 10000 字") String content,
        @NotNull(message = "请选择文件") MultipartFile file,
        @Size(max = 64, message = "目标终端编号无效") String targetTerminalId)
    {
    }

    public record LiveDraft(
        @NotBlank(message = "请输入直播标题") @Size(max = 120, message = "标题最多 120 字") String title,
        @Size(max = 10000, message = "说明最多 10000 字") String content,
        @Size(max = 64, message = "目标终端编号无效") String targetTerminalId)
    {
    }

    public record EditMedia(
        @NotBlank(message = "请输入通知标题") @Size(max = 120, message = "标题最多 120 字") String title,
        @Size(max = 10000, message = "说明最多 10000 字") String content,
        @NotNull(message = "缺少通知版本") @Positive(message = "通知版本无效") Integer expectedVersion,
        @Size(max = 64, message = "目标终端编号无效") String targetTerminalId)
    {
    }

    private static String caption(String content)
    {
        return content == null ? "" : content;
    }
}
