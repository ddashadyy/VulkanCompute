#pragma once

#include "bindings.hpp"

namespace vkc {

    class CommandList
    {
    public:
        explicit CommandList(Context& context);
        CommandList(const CommandList&) = delete;
        CommandList(CommandList&&) noexcept;

        ~CommandList();

        CommandList& operator=(const CommandList&) = delete;
        CommandList& operator=(CommandList&&) noexcept;

        void begin();

        // Upload takes a snapshot now. Read the downloaded buffer only after wait().
        template <class Range>
        void upload(Buffer& device, const Range& source)
        {
            auto elements = std::span(source);
            static_assert(std::is_trivially_copyable_v<typename decltype(elements)::value_type>);
            uploadBytes(device, std::as_bytes(elements));
        }

        [[nodiscard]] Buffer download(const Buffer& device);

        // Count logical elements. The shader must guard the last partial group.
        void dispatch(const Bindings& bindings, std::uint32_t count) { dispatchBytes(bindings, count, {}); }

        template <class T>
            requires std::is_trivially_copyable_v<T>
        void dispatch(const Bindings& bindings, std::uint32_t count, const T& params)
        {
            dispatchBytes(bindings, count, std::as_bytes(std::span(&params, 1)));
        }

        void barrier();
        void end();

        CommandList& submit();

        void wait();

    private:
        void uploadBytes(Buffer&, std::span<const std::byte>);
        void dispatchBytes(const Bindings&, std::uint32_t, std::span<const std::byte>);

        struct State;

        std::unique_ptr<State> state_;
    };

} // namespace vkc
