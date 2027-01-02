#include "gpu/device.hpp"

#include <VkBootstrap.h>
#include <vk_mem_alloc.h>
#include <volk.h>
#include <vulkan/vk_platform.h>
#include <vulkan/vulkan_core.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <format>
#include <functional>
#include <span>
#include <string>
#include <vector>

#include "base/image.hpp"
#include "gpu/types.hpp"
#include "gpu/vulkan.hpp"
#include "plataforma/window.hpp"

namespace adam {
namespace {

VKAPI_ATTR VkBool32 VKAPI_CALL onMessage(VkDebugUtilsMessageSeverityFlagBitsEXT /*severity*/,
                                         VkDebugUtilsMessageTypeFlagsEXT /*type*/,
                                         const VkDebugUtilsMessengerCallbackDataEXT* data, void* first) {
  std::fprintf(stderr, "Vulkan: %s\n", data->pMessage);
  auto& message = *static_cast<std::string*>(first);
  if (message.empty()) message = data->pMessage;
  return VK_FALSE;
}

template <class T>
T must(vkb::Result<T> result, const char* what) {
  if (!result) throw VulkanError(std::string(what) + ": " + result.error().message());
  return result.value();
}

VkSampler makeSampler(VkDevice device, VkFilter filter, bool compare, bool repeat = false) {
  // Só a leitura lisa troca de nível e olha mais longe na direção em que a textura está deitada.
  const bool levels = filter == VK_FILTER_LINEAR && !compare;
  const VkSamplerAddressMode mode =
      repeat ? VK_SAMPLER_ADDRESS_MODE_REPEAT : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  const VkSamplerCreateInfo info{.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
                                 .magFilter = filter,
                                 .minFilter = filter,
                                 .mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
                                 .addressModeU = mode,
                                 .addressModeV = mode,
                                 .addressModeW = mode,
                                 .anisotropyEnable = levels ? VK_TRUE : VK_FALSE,
                                 .maxAnisotropy = 8,
                                 .compareEnable = compare ? VK_TRUE : VK_FALSE,
                                 .compareOp = VK_COMPARE_OP_GREATER_OR_EQUAL,
                                 .maxLod = levels ? VK_LOD_CLAMP_NONE : 0};
  VkSampler sampler = VK_NULL_HANDLE;
  check(vkCreateSampler(device, &info, nullptr, &sampler), "não consegui criar um leitor de textura");
  return sampler;
}

}  // namespace

VkFormat vulkanFormat(Format format) {
  switch (format) {
    case Format::hdr:
      return VK_FORMAT_R16G16B16A16_SFLOAT;
    case Format::motion:
      return VK_FORMAT_R16G16_SFLOAT;
    case Format::pair:
      return VK_FORMAT_R8G8_UNORM;
    case Format::depth:
      return VK_FORMAT_D32_SFLOAT;
    case Format::packedColor:
      return VK_FORMAT_BC7_UNORM_BLOCK;
    case Format::packedRelief:
    case Format::packedFinish:
      return VK_FORMAT_BC5_UNORM_BLOCK;
    case Format::color:
      break;
  }
  return VK_FORMAT_R8G8B8A8_UNORM;
}

// Os dois canais do acabamento voltam para o lugar deles.
VkComponentMapping channelsOf(Format format) {
  if (format != Format::packedFinish) return {};
  return {VK_COMPONENT_SWIZZLE_ONE, VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_G, VK_COMPONENT_SWIZZLE_ONE};
}

VkImageAspectFlags aspectOf(Format format) {
  return format == Format::depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
}

Device::Device(const Window* window, bool validate, bool rays) : debug(validate) {
  try {
    openDevice(openInstance(window, validate), rays);
    openTable();
  } catch (...) {
    close();
    throw;
  }
}

Device::~Device() { close(); }

vkb::Instance Device::openInstance(const Window* window, bool validate) {
  if (window != nullptr) {
    volkInitializeCustom(reinterpret_cast<PFN_vkGetInstanceProcAddr>(Window::vulkanLoader()));
  } else if (volkInitialize() != VK_SUCCESS) {
    throw VulkanError("este computador não tem Vulkan. Instale ou atualize o driver da placa de vídeo");
  }
  vkb::InstanceBuilder builder(vkGetInstanceProcAddr);
  builder.set_app_name("Adam").require_api_version(1, 3, 0);
  if (window != nullptr) {
    for (const char* const extension : Window::vulkanExtensions()) builder.enable_extension(extension);
  }
  if (validate) {
    const auto system = must(vkb::SystemInfo::get_system_info(vkGetInstanceProcAddr), "Vulkan");
    if (!system.validation_layers_available) {
      throw VulkanError(
          "falta a validação do Vulkan. No Arch: vulkan-validation-layers; no Ubuntu: "
          "vulkan-validationlayers");
    }
    builder.enable_validation_layers()
        .add_validation_feature_enable(VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT)
        .set_debug_callback(onMessage)
        .set_debug_callback_user_data_pointer(firstMessage_.get())
        .set_debug_messenger_severity(VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                                      VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)
        .set_debug_messenger_type(VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT);
  }
  const vkb::Instance built = must(builder.build(), "não consegui iniciar o Vulkan");
  instance = built.instance;
  messenger_ = built.debug_messenger;
  volkLoadInstanceOnly(instance);
  if (window == nullptr) return built;
  const auto number = window->vulkanSurface(instance);
  if (!number) throw VulkanError(number.error().message);
  surface = std::bit_cast<VkSurfaceKHR>(*number);
  return built;
}

bool Device::askRays(vkb::PhysicalDevice& chosen) {
  const std::vector<const char*> names = {VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME,
                                          VK_KHR_RAY_QUERY_EXTENSION_NAME,
                                          VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME};
  VkPhysicalDeviceFeatures wide{};
  wide.shaderInt64 = VK_TRUE;
  VkPhysicalDeviceAccelerationStructureFeaturesKHR trees{
      .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR};
  trees.accelerationStructure = VK_TRUE;
  VkPhysicalDeviceRayQueryFeaturesKHR query{.sType =
                                                VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR};
  query.rayQuery = VK_TRUE;
  return chosen.enable_extensions_if_present(names) && chosen.enable_features_if_present(wide) &&
         chosen.enable_extension_features_if_present(trees) &&
         chosen.enable_extension_features_if_present(query);
}

bool Device::askFault(vkb::PhysicalDevice& chosen) {
  VkPhysicalDeviceFaultFeaturesEXT faults{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FAULT_FEATURES_EXT};
  faults.deviceFault = VK_TRUE;
  return chosen.enable_extension_if_present(VK_EXT_DEVICE_FAULT_EXTENSION_NAME) &&
         chosen.enable_extension_features_if_present(faults);
}

std::string Device::fault() const {
  std::string out = name;
  if (!tells_) return out;
  VkDeviceFaultCountsEXT counts{.sType = VK_STRUCTURE_TYPE_DEVICE_FAULT_COUNTS_EXT};
  if (vkGetDeviceFaultInfoEXT(handle, &counts, nullptr) != VK_SUCCESS) return out;
  std::vector<VkDeviceFaultAddressInfoEXT> addresses(counts.addressInfoCount);
  std::vector<VkDeviceFaultVendorInfoEXT> vendor(counts.vendorInfoCount);
  counts.vendorBinarySize = 0;
  VkDeviceFaultInfoEXT info{.sType = VK_STRUCTURE_TYPE_DEVICE_FAULT_INFO_EXT,
                            .pAddressInfos = addresses.data(),
                            .pVendorInfos = vendor.data()};
  if (vkGetDeviceFaultInfoEXT(handle, &counts, &info) < 0) return out;
  out += std::format(": {}", std::string(std::data(info.description)));
  for (const VkDeviceFaultAddressInfoEXT& at : std::span(addresses).first(counts.addressInfoCount))
    out += std::format("; endereço {:#x}, tipo {}", at.reportedAddress, static_cast<int>(at.addressType));
  for (const VkDeviceFaultVendorInfoEXT& one : std::span(vendor).first(counts.vendorInfoCount))
    out += std::format("; {} ({:#x}, {:#x})", std::string(std::data(one.description)), one.vendorFaultCode,
                       one.vendorFaultData);
  return out;
}

void Device::openDevice(const vkb::Instance& instanceInfo, bool rays) {
  VkPhysicalDeviceVulkan12Features v12{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
  v12.descriptorIndexing = VK_TRUE;
  v12.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
  v12.descriptorBindingSampledImageUpdateAfterBind = VK_TRUE;
  v12.descriptorBindingUpdateUnusedWhilePending = VK_TRUE;
  v12.descriptorBindingPartiallyBound = VK_TRUE;
  v12.runtimeDescriptorArray = VK_TRUE;
  v12.scalarBlockLayout = VK_TRUE;
  v12.bufferDeviceAddress = VK_TRUE;
  VkPhysicalDeviceVulkan13Features v13{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
  v13.synchronization2 = VK_TRUE;
  v13.dynamicRendering = VK_TRUE;
  v13.shaderDemoteToHelperInvocation = VK_TRUE;

  VkPhysicalDeviceFeatures basic{};
  basic.samplerAnisotropy = VK_TRUE;
  basic.textureCompressionBC = VK_TRUE;
  basic.independentBlend = VK_TRUE;
  basic.fragmentStoresAndAtomics = VK_TRUE;

  vkb::PhysicalDeviceSelector selector(instanceInfo);
  selector.set_minimum_version(1, 3)
      .set_required_features(basic)
      .set_required_features_12(v12)
      .set_required_features_13(v13);
  if (surface == VK_NULL_HANDLE) {
    selector.defer_surface_initialization().require_present(false);
  } else {
    selector.set_surface(surface).add_required_extension(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
  }
  vkb::PhysicalDevice chosen = must(selector.select(), "nenhuma placa de vídeo serve (Vulkan 1.3)");
  physical = chosen.physical_device;
  name = chosen.name;
  traces = rays && askRays(chosen);
  tells_ = askFault(chosen);
  if (traces) {
    VkPhysicalDeviceAccelerationStructurePropertiesKHR trees{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR};
    VkPhysicalDeviceProperties2 about{.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,
                                      .pNext = &trees};
    vkGetPhysicalDeviceProperties2(physical, &about);
    scratchStep = trees.minAccelerationStructureScratchOffsetAlignment;
  }
  const vkb::Device built = must(vkb::DeviceBuilder(chosen).build(), "não consegui abrir a placa de vídeo");
  handle = built.device;
  volkLoadDevice(handle);
  queue = must(built.get_queue(vkb::QueueType::graphics), "a placa não desenha");
  family = must(built.get_queue_index(vkb::QueueType::graphics), "a placa não desenha");

  const VmaVulkanFunctions functions{.vkGetInstanceProcAddr = vkGetInstanceProcAddr,
                                     .vkGetDeviceProcAddr = vkGetDeviceProcAddr};
  const VmaAllocatorCreateInfo info{.flags = VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT,
                                    .physicalDevice = physical,
                                    .device = handle,
                                    .pVulkanFunctions = &functions,
                                    .instance = instance,
                                    .vulkanApiVersion = VK_API_VERSION_1_3};
  check(vmaCreateAllocator(&info, &allocator), "não consegui preparar a memória de vídeo");
  const VkCommandPoolCreateInfo pool{.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
                                     .flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT,
                                     .queueFamilyIndex = family};
  check(vkCreateCommandPool(handle, &pool, nullptr, &commands_), "não consegui preparar os comandos");
}

void Device::openTable() {
  // Na ordem de shaders/table.slang: liso, em pixels, sombra, liso com repetição.
  samplers_.push_back(makeSampler(handle, VK_FILTER_LINEAR, false));
  samplers_.push_back(makeSampler(handle, VK_FILTER_NEAREST, false));
  samplers_.push_back(makeSampler(handle, VK_FILTER_LINEAR, true));
  samplers_.push_back(makeSampler(handle, VK_FILTER_LINEAR, false, true));
  std::vector<VkDescriptorSetLayoutBinding> bindings = {{.binding = 0,
                                                         .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                                                         .descriptorCount = maxTextures,
                                                         .stageFlags = VK_SHADER_STAGE_ALL}};
  for (const VkSampler& sampler : samplers_) {
    bindings.push_back({.binding = static_cast<std::uint32_t>(bindings.size()),
                        .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER,
                        .descriptorCount = 1,
                        .stageFlags = VK_SHADER_STAGE_ALL,
                        .pImmutableSamplers = &sampler});
  }
  std::vector<VkDescriptorBindingFlags> bindingFlags(bindings.size(), 0);
  bindingFlags.front() =
      flags(VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT, VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT,
            VK_DESCRIPTOR_BINDING_UPDATE_UNUSED_WHILE_PENDING_BIT);
  const VkDescriptorSetLayoutBindingFlagsCreateInfo flagInfo{
      .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO,
      .bindingCount = static_cast<std::uint32_t>(bindingFlags.size()),
      .pBindingFlags = bindingFlags.data()};
  const VkDescriptorSetLayoutCreateInfo setInfo{
      .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
      .pNext = &flagInfo,
      .flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT,
      .bindingCount = static_cast<std::uint32_t>(bindings.size()),
      .pBindings = bindings.data()};
  check(vkCreateDescriptorSetLayout(handle, &setInfo, nullptr, &setLayout), "lista de texturas");
  const VkPushConstantRange push{.stageFlags = VK_SHADER_STAGE_ALL, .offset = 0, .size = pushSize};
  const VkPipelineLayoutCreateInfo layoutInfo{.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
                                              .setLayoutCount = 1,
                                              .pSetLayouts = &setLayout,
                                              .pushConstantRangeCount = 1,
                                              .pPushConstantRanges = &push};
  check(vkCreatePipelineLayout(handle, &layoutInfo, nullptr, &layout), "parâmetros dos shaders");
  const std::array<VkDescriptorPoolSize, 2> sizes = {
      {{.type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, .descriptorCount = maxTextures},
       {.type = VK_DESCRIPTOR_TYPE_SAMPLER,
        .descriptorCount = static_cast<std::uint32_t>(samplers_.size())}}};
  const VkDescriptorPoolCreateInfo poolInfo{.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
                                            .flags = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT,
                                            .maxSets = 1,
                                            .poolSizeCount = sizes.size(),
                                            .pPoolSizes = sizes.data()};
  check(vkCreateDescriptorPool(handle, &poolInfo, nullptr, &pool_), "lista de texturas");
  const VkDescriptorSetAllocateInfo setAllocate{.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
                                                .descriptorPool = pool_,
                                                .descriptorSetCount = 1,
                                                .pSetLayouts = &setLayout};
  check(vkAllocateDescriptorSets(handle, &setAllocate, &set), "lista de texturas");
  for (std::uint32_t slot = maxTextures; slot > 0; --slot) freeSlots_.push_back(slot - 1);
}

void Device::close() noexcept {
  if (handle != VK_NULL_HANDLE) {
    vkDestroyDescriptorPool(handle, pool_, nullptr);
    vkDestroyPipelineLayout(handle, layout, nullptr);
    vkDestroyDescriptorSetLayout(handle, setLayout, nullptr);
    for (const VkSampler sampler : samplers_) vkDestroySampler(handle, sampler, nullptr);
    vkDestroyCommandPool(handle, commands_, nullptr);
    vmaDestroyAllocator(allocator);
    vkDestroyDevice(handle, nullptr);
  }
  if (instance != VK_NULL_HANDLE) {
    if (surface != VK_NULL_HANDLE) vkDestroySurfaceKHR(instance, surface, nullptr);
    if (messenger_ != VK_NULL_HANDLE) vkDestroyDebugUtilsMessengerEXT(instance, messenger_, nullptr);
    vkDestroyInstance(instance, nullptr);
  }
}

Buffer Device::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, bool mapped) const {
  const VkBufferCreateInfo info{.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
                                .size = std::max<VkDeviceSize>(size, 16),
                                .usage = usage};
  VmaAllocationCreateInfo memory{};
  memory.usage = VMA_MEMORY_USAGE_AUTO;
  if (mapped) {
    // Só a captura é lida de volta; o resto a CPU apenas escreve.
    memory.flags =
        VMA_ALLOCATION_CREATE_MAPPED_BIT | ((usage & VK_BUFFER_USAGE_TRANSFER_DST_BIT) != 0
                                                ? VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT
                                                : VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT);
  }
  Buffer buffer{.size = info.size};
  VmaAllocationInfo result{};
  check(vmaCreateBuffer(allocator, &info, &memory, &buffer.handle, &buffer.memory, &result),
        "faltou memória de vídeo");
  buffer.mapped = static_cast<std::byte*>(result.pMappedData);
  if ((usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) != 0) {
    const VkBufferDeviceAddressInfo address{.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO,
                                            .buffer = buffer.handle};
    buffer.address = vkGetBufferDeviceAddress(handle, &address);
  }
  return buffer;
}

Texture Device::createTexture(Extent extent, Format format, VkImageUsageFlags usage, std::uint32_t levels,
                              bool fine) {
  if (freeSlots_.empty()) throw VulkanError("texturas demais ao mesmo tempo");
  const VkImageCreateInfo info{.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                               .imageType = VK_IMAGE_TYPE_2D,
                               .format = vulkanFormat(format),
                               .extent = {extent.width, extent.height, 1},
                               .mipLevels = levels,
                               .arrayLayers = 1,
                               .samples = fine ? VK_SAMPLE_COUNT_4_BIT : VK_SAMPLE_COUNT_1_BIT,
                               .tiling = VK_IMAGE_TILING_OPTIMAL,
                               .usage = fine ? usage : usage | VK_IMAGE_USAGE_SAMPLED_BIT};
  VmaAllocationCreateInfo memory{};
  memory.usage = VMA_MEMORY_USAGE_AUTO;
  Texture texture{.extent = extent, .format = format, .fine = fine};
  check(vmaCreateImage(allocator, &info, &memory, &texture.handle, &texture.memory, nullptr),
        "faltou memória de vídeo");
  const VkImageViewCreateInfo view{.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                                   .image = texture.handle,
                                   .viewType = VK_IMAGE_VIEW_TYPE_2D,
                                   .format = info.format,
                                   .components = channelsOf(format),
                                   .subresourceRange = {aspectOf(format), 0, levels, 0, 1}};
  check(vkCreateImageView(handle, &view, nullptr, &texture.view), "não consegui usar a textura");
  if (fine) return texture;
  texture.slot = freeSlots_.back();
  freeSlots_.pop_back();
  const VkDescriptorImageInfo image{.imageView = texture.view,
                                    .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
  const VkWriteDescriptorSet write{.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                                   .dstSet = set,
                                   .dstBinding = 0,
                                   .dstArrayElement = texture.slot,
                                   .descriptorCount = 1,
                                   .descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                                   .pImageInfo = &image};
  vkUpdateDescriptorSets(handle, 1, &write, 0, nullptr);
  return texture;
}

void Device::destroy(const Buffer& buffer) const {
  vmaDestroyBuffer(allocator, buffer.handle, buffer.memory);
}

void Device::destroy(const RaySolid& solid) const {
  if (solid.handle != VK_NULL_HANDLE) vkDestroyAccelerationStructureKHR(handle, solid.handle, nullptr);
  destroy(solid.memory);
}

void Device::destroy(const Texture& texture) {
  vkDestroyImageView(handle, texture.view, nullptr);
  vmaDestroyImage(allocator, texture.handle, texture.memory);
  if (!texture.fine) freeSlots_.push_back(texture.slot);
}

void Device::runNow(const std::function<void(VkCommandBuffer)>& record) const {
  const VkCommandBufferAllocateInfo allocate{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
                                             .commandPool = commands_,
                                             .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
                                             .commandBufferCount = 1};
  VkCommandBuffer command = VK_NULL_HANDLE;
  check(vkAllocateCommandBuffers(handle, &allocate, &command), "não consegui preparar os comandos");
  const VkCommandBufferBeginInfo begin{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
                                       .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
  check(vkBeginCommandBuffer(command, &begin), "não consegui gravar os comandos");
  record(command);
  check(vkEndCommandBuffer(command), "não consegui gravar os comandos");
  const VkCommandBufferSubmitInfo commandInfo{.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO,
                                              .commandBuffer = command};
  const VkSubmitInfo2 submit{.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2,
                             .commandBufferInfoCount = 1,
                             .pCommandBufferInfos = &commandInfo};
  check(vkQueueSubmit2(queue, 1, &submit, VK_NULL_HANDLE), "a placa recusou os comandos");
  check(vkQueueWaitIdle(queue), "a placa parou de responder");
  vkFreeCommandBuffers(handle, commands_, 1, &command);
}

void Device::checkMessages() const {
  if (!firstMessage_->empty()) throw VulkanError("a validação do Vulkan reclamou: " + *firstMessage_);
}

}  // namespace adam
