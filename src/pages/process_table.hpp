#pragma once

#include "models/process.hpp"
#include "pages/services.hpp"
#include "ui/data_table.hpp"
#include "ui/text_field.hpp"
#include <memory>
#include <vector>

namespace computer_center::pages
{
    // sortable, searchable process list with details of the selected process
    class ProcessTable
    {
        public:
            enum class Column
            {
                Pid,
                Name,
                User,
                Cpu,
                Memory,
                Resident,
                Threads,
                State
            };

            ProcessTable(Services& services, Column sortColumn);
            void render(ui::UiContext& ctx, const ui::Rect& rect);
            bool onEvent(const SDL_Event& event);
            void blur() { m_filter.blur(); }

        private:
            void update();
            void select(std::int32_t pid);
            void requestDetails();
            void renderDetails(ui::UiContext& ctx, const ui::Rect& rect);
            Services& m_services;
            ui::TableState m_table;
            ui::TextField m_filter;
            std::shared_ptr<const models::ProcessSnapshot> m_snapshot;
            std::vector<std::size_t> m_rows; // indices into the snapshot
            int m_sortedColumn = -1;
            bool m_sortedDescending = true;
            std::string m_sortedFilter;
            using Details = std::shared_ptr<const models::ProcessDetails>;
            std::shared_ptr<AsyncValue<Details>> m_details = std::make_shared<AsyncValue<Details>>();
            const models::ProcessSnapshot* m_detailsFor = nullptr;
    };
}
