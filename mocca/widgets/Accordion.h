#pragma once
#include "Component.h"
#include "behaviors/Primitive.h"
#include "behaviors/State.h"
#include <optional>
#include <string>
#include <vector>

namespace mocca::widgets
{
	struct AccordionState;
	struct Accordion_t;

	class AccordionController
	{
	public:
		AccordionController() = default;

		[[nodiscard]] auto Bound() const -> bool;
		[[nodiscard]] auto GetValue() const -> std::vector<std::string>;
		[[nodiscard]] auto IsOpen(std::string_view value) const -> bool;

		[[nodiscard]] auto SetValue(std::vector<std::string> value) const
			-> bool;
		[[nodiscard]] auto Open(std::string_view value) const -> bool;
		[[nodiscard]] auto Close(std::string_view value) const -> bool;
		[[nodiscard]] auto Toggle(std::string_view value) const -> bool;
		[[nodiscard]] auto OpenAll() const -> bool;
		[[nodiscard]] auto CloseAll() const -> bool;
		void Focus(std::optional<std::string_view> value = std::nullopt) const;

	private:
		struct Link
		{
			behaviors::PrimitiveRef<AccordionState> State;
		};

		std::shared_ptr<Link> _link = std::make_shared<Link>();
		friend struct Accordion_t;
	};

	struct AccordionProps
	{
		mc_baseComponentProps;

		std::optional<std::vector<std::string>> Value;
		std::vector<std::string> DefaultValue;
		std::function<
			void(const std::vector<std::string>&, behaviors::ChangeDetails&)>
			OnValueChange;

		bool Multiple = false;
		bool Collapsible = true;
		bool Disabled = false;
		bool KeepMounted = false;
		bool Debug = false;

		AccordionController Controller;

		mc_childComponentProps;
	};

	struct AccordionItemProps
	{
		mc_baseComponentProps;

		std::string Value;
		bool Disabled = false;
		std::function<void(bool, behaviors::ChangeDetails&)> OnOpenChange;
		std::function<void(bool)> OnOpenChangeComplete;

		mc_childComponentProps;
	};

	struct AccordionHeaderProps
	{
		mc_baseComponentProps;

		int Level = 3;

		mc_childComponentProps;
	};

	struct AccordionTriggerProps
	{
		mc_baseComponentProps;

		bool Disabled = false;

		mc_childComponentProps;
	};

	struct AccordionPanelProps
	{
		mc_baseComponentProps;

		std::optional<bool> KeepMounted;

		mc_childComponentProps;
	};

	mc_defineComponentHead(Accordion, AccordionProps)
	{
	public:
		[[nodiscard]] static auto Controller()  -> AccordionController
		{
			return AccordionController{};
		}

		mc_defineComponentNested(Item, AccordionItemProps);
		mc_defineComponentNested(Header, AccordionHeaderProps);
		mc_defineComponentNested(Trigger, AccordionTriggerProps);
		mc_defineComponentNested(Panel, AccordionPanelProps);

		mc_defineComponentBody(Accordion, AccordionProps);
	};

	inline constexpr Accordion_t Accordion{};
}
