#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace OSFSettings
{
    struct BindingRecord
    {
        std::string action;
        std::uint32_t context{}, device{}, slot{}, key{}, modifier{};
        bool visibleInControls{ true };
    };

    class BindingSnapshot
    {
    public:
        enum class Status { Loading, Ready, Unavailable };
        struct Value
        {
            std::uint32_t generation{};
            Status status{ Status::Unavailable };
            std::vector<BindingRecord> records;
        };

        std::uint32_t Begin()
        {
            return NextGeneration(Status::Loading);
        }
        void Publish(std::uint32_t generation, Status status, std::vector<BindingRecord> records = {})
        {
            auto publication = std::make_shared<const Value>(Value{ generation, status, std::move(records) });
            std::scoped_lock lock(m_mutex);
            if (generation == m_value->generation) m_value.swap(publication);
        }
        std::shared_ptr<const Value> Read() const
        {
            std::scoped_lock lock(m_mutex);
            return m_value;
        }
        void Invalidate()
        {
            NextGeneration(Status::Unavailable);
        }

    private:
        std::uint32_t NextGeneration(Status status)
        {
            auto next = std::make_shared<Value>();
            next->status = status;
            std::shared_ptr<const Value> retired;
            {
                std::scoped_lock lock(m_mutex);
                next->generation = m_value->generation + 1;
                retired = std::exchange(m_value, next);
            }
            return next->generation;
        }
        mutable std::mutex m_mutex;
        std::shared_ptr<const Value> m_value{std::make_shared<const Value>()};
    };

    std::uint32_t RequestBindingSnapshot(const std::shared_ptr<BindingSnapshot>& mailbox);
}
