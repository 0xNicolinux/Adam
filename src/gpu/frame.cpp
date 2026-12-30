#include "gpu/frame.hpp"

#include <volk.h>
#include <vulkan/vulkan_core.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "base/image.hpp"
#include "gpu/barriers.hpp"
#include "gpu/commands.hpp"
#include "gpu/device.hpp"
#include "gpu/graph.hpp"
#include "gpu/types.hpp"
#include "gpu/vulkan.hpp"

namespace adam {
namespace {

constexpr VkDeviceSize chunkSize = 1U << 20U;
constexpr VkDeviceSize alignment = 16;
constexpr std::uint32_t maxStamps = 256;

VkImageUsageFlags usageOf(Format format, bool fine) {
  if (fine) return VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
  return format == Format::depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT
                                 : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
}

VkRenderingAttachmentInfo attachment(const Target& target, const ImagePool::Entry& entry) {
  VkRenderingAttachmentInfo info{.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
                                 .imageView = entry.texture.view,
                                 .imageLayout = entry.use.layout,
                                 .loadOp = VK_ATTACHMENT_LOAD_OP_LOAD,
                                 .storeOp = VK_ATTACHMENT_STORE_OP_STORE};
  if (target.clear) {
    info.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    std::memcpy(&info.clearValue, target.clear->data(), sizeof(*target.clear));
  }
  return info;
}

}  // namespace

ImagePool::~ImagePool() {
  for (const auto& entry : entries_) device_.destroy(entry->texture);
}

std::vector<ImagePool::Entry*> ImagePool::prepare(const Graph& graph, std::vector<Texture>& leaving) {
  std::vector<Entry*> found;
  for (const auto& entry : entries_) entry->wanted = false;
  for (const GraphImage& image : graph.images()) {
    const auto same = std::ranges::find_if(entries_, [&](const auto& entry) {
      return !entry->wanted && entry->name == image.name && entry->texture.extent == image.extent &&
             entry->texture.format == image.format && entry->texture.fine == image.fine;
    });
    if (same == entries_.end()) {
      entries_.push_back(std::make_unique<Entry>(
          image.name, device_.createTexture(image.extent, image.format, usageOf(image.format, image.fine), 1,
                                            image.fine)));
      found.push_back(entries_.back().get());
    } else {
      found.push_back(same->get());
    }
    found.back()->wanted = true;
    // Sem kept, o conteúdo do quadro passado não interessa, mas é preciso esperar quem ainda o usa.
    if (!image.kept) found.back()->use.layout = VK_IMAGE_LAYOUT_UNDEFINED;
  }
  const auto leftover = [&](const std::unique_ptr<Entry>& entry) {
    if (entry->wanted) entry->idle = 0;
    if (entry->wanted || graph.holding()) return false;
    ++entry->idle;
    return entry->idle > 60 ||
           (entry->idle > 0 && std::ranges::contains(graph.images(), entry->name, &GraphImage::name));
  };
  const auto first = std::ranges::stable_partition(entries_, std::not_fn(leftover)).begin();
  for (auto at = first; at != entries_.end(); ++at) leaving.push_back((*at)->texture);
  entries_.erase(first, entries_.end());
  return found;
}

MemoryPool::~MemoryPool() {
  for (const auto& [name, buffer] : known_) device_.destroy(buffer);
}

std::vector<Buffer> MemoryPool::prepare(const Graph& graph, std::vector<Buffer>& leaving) {
  std::vector<Buffer> out;
  for (const GraphMemory& wanted : graph.buffers()) {
    Buffer& buffer = known_[wanted.name];
    if (buffer.size < wanted.size) {
      if (buffer.handle != VK_NULL_HANDLE) leaving.push_back(buffer);
      buffer =
          device_.createBuffer(wanted.size,
                               flags(VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                     VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) |
                                   device_.treeInput(),
                               false);
    }
    out.push_back(buffer);
  }
  return out;
}

void Stopwatch::add(const std::string& name, double milliseconds) {
  now_ += milliseconds;
  // Os primeiros quadros depois de abrir custam mais: se houver outros, não contam.
  if (!opened_ && frames_ == opening) {
    opened_ = true;
    frames_ = 0;
    sums_.clear();
    nows_.clear();
  }
  const auto known = std::ranges::find(sums_, name, &PassTime::name);
  if (known != sums_.end()) {
    known->milliseconds += milliseconds;
    nows_.at(static_cast<std::size_t>(known - sums_.begin())) += milliseconds;
  } else {
    sums_.push_back({.name = name, .milliseconds = milliseconds, .recent = milliseconds});
    nows_.push_back(milliseconds);
  }
}

void Stopwatch::endFrame() {
  ++frames_;
  last_ = std::exchange(now_, 0);
  for (std::size_t i = 0; i < sums_.size(); ++i) {
    sums_[i].latest = std::exchange(nows_[i], 0);
    sums_[i].recent += (sums_[i].latest - sums_[i].recent) / 30;
  }
}

std::vector<PassTime> Stopwatch::average() const {
  std::vector<PassTime> out = sums_;
  for (PassTime& pass : out) pass.milliseconds /= std::max(frames_, 1U);
  return out;
}

Frame::Frame(Device& d, const Resources& r, Stopwatch* stopwatch)
    : device(d), resources(r), raised(d), stopwatch_(stopwatch) {
  const VkCommandPoolCreateInfo pool{.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
                                     .queueFamilyIndex = device.family};
  check(vkCreateCommandPool(device.handle, &pool, nullptr, &pool_), "não consegui preparar o quadro");
  const VkCommandBufferAllocateInfo allocate{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
                                             .commandPool = pool_,
                                             .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
                                             .commandBufferCount = 1};
  check(vkAllocateCommandBuffers(device.handle, &allocate, &commands), "não consegui preparar o quadro");
  const VkFenceCreateInfo fence{.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
                                .flags = VK_FENCE_CREATE_SIGNALED_BIT};
  check(vkCreateFence(device.handle, &fence, nullptr, &done), "não consegui preparar o quadro");
  const VkSemaphoreCreateInfo semaphore{.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
  check(vkCreateSemaphore(device.handle, &semaphore, nullptr, &acquired), "não consegui preparar o quadro");
  if (stopwatch_ == nullptr) return;
  const VkQueryPoolCreateInfo clock{.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
                                    .queryType = VK_QUERY_TYPE_TIMESTAMP,
                                    .queryCount = maxStamps};
  check(vkCreateQueryPool(device.handle, &clock, nullptr, &clock_), "a placa não mede o tempo");
}

Frame::~Frame() {
  for (const Buffer& chunk : chunks_) device.destroy(chunk);
  vkDestroyQueryPool(device.handle, clock_, nullptr);
  vkDestroySemaphore(device.handle, acquired, nullptr);
  vkDestroyFence(device.handle, done, nullptr);
  vkDestroyCommandPool(device.handle, pool_, nullptr);
}

void Frame::wait() const {
  check(vkWaitForFences(device.handle, 1, &done, VK_TRUE, UINT64_MAX), "a placa parou de responder");
}

void Frame::readTimes() {
  if (stamps_ == 0) return;
  std::vector<std::uint64_t> ticks(stamps_);
  check(vkGetQueryPoolResults(device.handle, clock_, 0, stamps_, ticks.size() * sizeof(ticks[0]),
                              ticks.data(), sizeof(ticks[0]), VK_QUERY_RESULT_64_BIT),
        "não consegui ler os tempos da placa");
  VkPhysicalDeviceProperties about{};
  vkGetPhysicalDeviceProperties(device.physical, &about);
  // Cada passada vai do fim da anterior ao fim dela: a soma é o quadro inteiro.
  for (std::size_t i = 0; i < timed_.size(); ++i) {
    const auto went = static_cast<double>(ticks[i + 1] - ticks[i]);
    stopwatch_->add(timed_[i], went * static_cast<double>(about.limits.timestampPeriod) / 1e6);
  }
  stopwatch_->endFrame();
  stamps_ = 0;
  timed_.clear();
}

void Frame::stamp() {
  if (stopwatch_ == nullptr || stamps_ == maxStamps) return;
  vkCmdWriteTimestamp2(commands, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, clock_, stamps_++);
}

void Frame::begin() {
  wait();
  readTimes();
  kept.clear();
  raised.clear();
  // O maior pedaço basta para o próximo quadro, se ele for parecido com este.
  while (chunks_.size() > 1) {
    device.destroy(chunks_.front());
    chunks_.erase(chunks_.begin());
  }
  used_ = 0;
  shared_.clear();
  check(vkResetCommandPool(device.handle, pool_, 0), "não consegui recomeçar o quadro");
  const VkCommandBufferBeginInfo info{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
                                      .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
  check(vkBeginCommandBuffer(commands, &info), "não consegui recomeçar o quadro");
  if (stopwatch_ != nullptr) vkCmdResetQueryPool(commands, clock_, 0, maxStamps);
  stamp();
}

std::uint64_t Frame::upload(std::span<const std::byte> bytes) {
  const VkDeviceSize start = (used_ + alignment - 1) / alignment * alignment;
  if (chunks_.empty() || start + bytes.size() > chunks_.back().size) {
    const VkDeviceSize last = chunks_.empty() ? chunkSize / 2 : chunks_.back().size;
    chunks_.push_back(device.createBuffer(std::max<VkDeviceSize>(last * 2, bytes.size()),
                                          VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT, true));
    used_ = 0;
    return upload(bytes);
  }
  const Buffer& chunk = chunks_.back();
  if (!bytes.empty()) std::memcpy(chunk.mapped + start, bytes.data(), bytes.size());
  used_ = start + bytes.size();
  return chunk.address + start;
}

std::uint64_t Frame::share(std::span<const std::byte> bytes) {
  const auto [known, fresh] = shared_.try_emplace({bytes.data(), bytes.size()});
  if (fresh) known->second = upload(bytes);
  return known->second;
}

void Frame::run(const Graph& graph, std::vector<ImagePool::Entry*> graphImages,
                std::vector<Buffer> graphMemories) {
  images = std::move(graphImages);
  memories = std::move(graphMemories);
  vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, device.layout, 0, 1, &device.set, 0,
                          nullptr);
  stamp();
  // O que foi gravado entre begin e run.
  if (stopwatch_ != nullptr) timed_.emplace_back("cópias e malhas novas");
  for (const Pass& pass : graph.passes()) {
    runPass(pass);
    if (stopwatch_ == nullptr || stamps_ == maxStamps) continue;
    stamp();
    timed_.push_back(pass.name);
  }
}

// Espera quem ainda usa a memória da passada e zera a que ela vai preencher.
void Frame::prepareMemory(const Pass& pass) const {
  const auto wait = [&](VkPipelineStageFlags2 from, VkAccessFlags2 made, VkPipelineStageFlags2 to,
                        VkAccessFlags2 wanted) {
    const VkMemoryBarrier2 barrier{.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
                                   .srcStageMask = from,
                                   .srcAccessMask = made,
                                   .dstStageMask = to,
                                   .dstAccessMask = wanted};
    const VkDependencyInfo info{
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO, .memoryBarrierCount = 1, .pMemoryBarriers = &barrier};
    vkCmdPipelineBarrier2(commands, &info);
  };
  constexpr VkPipelineStageFlags2 paint = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
  constexpr VkPipelineStageFlags2 clear = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
  constexpr VkAccessFlags2 write = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
  constexpr VkAccessFlags2 read = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
  if (!pass.consults.empty()) wait(paint, write, paint | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT, read);
  if (pass.fills.empty()) return;
  // Os raios do quadro anterior também podem estar lendo dela.
  const VkPipelineStageFlags2 trees =
      device.traces ? VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR : VK_PIPELINE_STAGE_2_NONE;
  wait(paint | trees, write, clear, VK_ACCESS_2_TRANSFER_WRITE_BIT);
  for (const GraphBuffer buffer : pass.fills) {
    vkCmdFillBuffer(commands, memories.at(buffer.index).handle, 0, VK_WHOLE_SIZE, 0);
  }
  wait(clear, VK_ACCESS_2_TRANSFER_WRITE_BIT, paint, read | write);
}

void Frame::runPass(const Pass& pass) {
  if (pass.raise) {
    raised.build(commands, *pass.raise, resources.solids, resources.buffers, memories);
    return;
  }
  Barriers barriers;
  const auto use = [&](GraphTexture texture, const ImageUse& next) {
    ImagePool::Entry& entry = *images[texture.index];
    barriers.change(entry.texture.handle, aspectOf(entry.texture.format), entry.use, next);
  };
  for (const GraphTexture texture : pass.reads) use(texture, uses::sampled);
  for (const Target& target : pass.colors) {
    use(target.texture, uses::colorTarget);
    if (target.average) use(*target.average, uses::colorTarget);
  }
  if (pass.depth) use(pass.depth->texture, uses::depthTarget);
  barriers.flush(commands);
  prepareMemory(pass);

  if (device.debug) {
    const VkDebugUtilsLabelEXT label{.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT,
                                     .pLabelName = pass.name.c_str()};
    vkCmdBeginDebugUtilsLabelEXT(commands, &label);
  }
  drawPass(pass);
  if (device.debug) vkCmdEndDebugUtilsLabelEXT(commands);
}

void Frame::drawPass(const Pass& pass) {
  Extent extent = pass.area.value_or(Extent{});
  if (pass.depth) extent = images[pass.depth->texture.index]->texture.extent;
  if (!pass.colors.empty()) extent = images[pass.colors.front().texture.index]->texture.extent;
  VkRenderingInfo info{.sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
                       .renderArea = {{0, 0}, {extent.width, extent.height}},
                       .layerCount = 1};
  std::vector<VkRenderingAttachmentInfo> colors;
  colors.reserve(pass.colors.size());
  for (const Target& target : pass.colors) {
    colors.push_back(attachment(target, *images[target.texture.index]));
    if (!target.average) continue;
    const ImagePool::Entry& average = *images[target.average->index];
    colors.back().resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
    colors.back().resolveImageView = average.texture.view;
    colors.back().resolveImageLayout = average.use.layout;
  }
  info.colorAttachmentCount = static_cast<std::uint32_t>(colors.size());
  info.pColorAttachments = colors.data();
  VkRenderingAttachmentInfo depth{};
  if (pass.depth) {
    depth = attachment(*pass.depth, *images[pass.depth->texture.index]);
    info.pDepthAttachment = &depth;
  }
  vkCmdBeginRendering(commands, &info);
  Commands list(*this);
  list.area({.width = extent.width, .height = extent.height});
  pass.draw(list);
  vkCmdEndRendering(commands);
}

}  // namespace adam
