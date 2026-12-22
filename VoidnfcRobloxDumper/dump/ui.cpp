#include "../globals.h"

void Dump::UI() {
	uintptr_t players = Roblox::FindFirstChild(Globals::dataModel, "Players");
	uintptr_t localPlayer = Roblox::GetFirstChild(players);
	uintptr_t playerGui = Roblox::FindFirstChild(localPlayer, "PlayerGui");

	uintptr_t enabledUi = Roblox::FindFirstChild(playerGui, "Enabled");
	uintptr_t disabledUi = Roblox::FindFirstChild(playerGui, "NotEnabled");

	Helper::DoBasicScan(BasicScanConfig<bool>(
		"ScreenGui_Enabled",
		"GuiObject",
		{ enabledUi, disabledUi },
		{ true, false },
		0x200,
		0x400
	));

	uintptr_t testFrame1 = Roblox::FindFirstChild(enabledUi, "Frame");

	Helper::DoBasicScan(BasicScanConfig<UDim2>(
		"Position",
		"GuiObject",
		{ testFrame1 },
		{ UDim2{ {0.144f, 27}, {0.122f, 87} } },
		0x0
	));

	Helper::DoBasicScan(BasicScanConfig<UDim2>(
		"Size",
		"GuiObject",
		{ testFrame1 },
		{ UDim2{ {0.433f, 100}, {0.211f, 100} } },
		0x0
	));

	uintptr_t visibleFrame = Roblox::FindFirstChild(enabledUi, "Visible");
	uintptr_t invisibleFrame = Roblox::FindFirstChild(enabledUi, "NotVisible");

	Helper::DoBasicScan(BasicScanConfig<bool>(
		"Visible",
		"GuiObject",
		{ visibleFrame, testFrame1, invisibleFrame },
		{ true, true, false },
		0x0,
		0x400
	));

	uintptr_t imageLabel = Roblox::FindFirstChild(enabledUi, "ImageLabel");

	Helper::DoBasicScan(BasicScanConfig<string>(
		"Image",
		"GuiObject",
		{ imageLabel },
		{ "rbxassetid://73879578225090" }
	));

	uintptr_t textLabel = Roblox::FindFirstChild(enabledUi, "TextLabel");
	uintptr_t textBox = Roblox::FindFirstChild(enabledUi, "TextBox");

	Helper::DoBasicScan(BasicScanConfig<string>(
		"Text",
		"GuiObject",
		{ textLabel },
		{ "<b>RbxDumper</b>" },
		0xaa8,
		0x1000,
		0x8
	));

	Helper::DoBasicScan(BasicScanConfig<bool>(
		"RichText",
		"GuiObject",
		{ textLabel, textBox },
		{ true, false },
		0xb25,
		0xb26
	));

	Helper::DoBasicScan(BasicScanConfig<Color3>(
		"BackgroundColor3",
		"GuiObject",
		{ visibleFrame },
		{ Color3{ 0.752941f, 0.752941f, 0.752941f } },
		0x0,
		0x1000,
		0x1,
		false,
		0.01f
	));

	Helper::DoBasicScan(BasicScanConfig<Color3>(
		"BorderColor3",
		"GuiObject",
		{ testFrame1 },
		{ Color3{ 0.752941f, 0.752941f, 0.752941f } },
		0x0,
		0x1000,
		0x1,
		false,
		0.01f
	));

	Helper::DoBasicScan(BasicScanConfig<Color3>(
		"TextColor3",
		"GuiObject",
		{ textLabel },
		{ Color3{ 0.752941f, 0.752941f, 0.752941f } },
		0x0,
		0x1000,
		0x1,
		false,
		0.01f
	));

	Helper::DoBasicScan(BasicScanConfig<int>(
		"LayoutOrder",
		"GuiObject",
		{ textLabel },
		{ -286 }
	));

	Helper::DoBasicScan(BasicScanConfig<int>(
		"ZIndex",
		"GuiObject",
		{ testFrame1 },
		{ 67 }
	));

	Helper::DoBasicScan(BasicScanConfig<float>(
		"BackgroundTransparency",
		"GuiObject",
		{ testFrame1 },
		{ 0.752f },
		0x0,
		0x1000,
		0x4,
		false,
		0.0001f
	));

	uintptr_t rotationOff = Helper::DoBasicScan(BasicScanConfig<float>(
		"Rotation",
		"GuiObject",
		{ textLabel },
		{ 9.72f },
		0x0,
		0x1000,
		0x1,
		false,
		0.01f
	)).value;

	Helper::DoBasicScan(BasicScanConfig<Vector2>(
		"AbsoluteSize",
		"GuiBase2D",
		{ testFrame1 },
		{ Vector2(446.4f, 214.151f) },
		0x0,
		0x1000,
		0x4
	));

	Helper::DoBasicScan(BasicScanConfig<Vector2>(
		"AbsolutePosition",
		"GuiBase2D",
		{ testFrame1 },
		{ Vector2(142.2f, 211.002f) },
		0x0,
		0x1000,
		0x4
	));

	Globals::offsets.add("AbsoluteRotation", "GuiBase2D", rotationOff, "float");

	uintptr_t uis = Roblox::FindFirstChild(Globals::dataModel, "UserInputService");

	bool found = false;
	if (Mem::IsValid(uis) && textBox) {
		for (uintptr_t i = 0x40; i < 0x500 && !found; i += sizeof(uintptr_t))
		{
			uintptr_t wis = Mem::Read<uintptr_t>(uis + i);
			if (!Mem::IsValid(wis)) continue;

			for (uintptr_t j = 0x20; j < 0x60; j += sizeof(uintptr_t))
			{
				uintptr_t focused = Mem::Read<uintptr_t>(wis + j);
				if (focused == textBox)
				{
					Globals::offsets.add("WindowInputState", "UserInputService", i, "unsigned __int64");
					Globals::offsets.add("CurrentTextBox", "WindowInputState", j, "unsigned __int64");
					found = true;
					break;
				}
			}
		}
	}

	if (!found)
	{
		Logger::Log(Logger::Level::Warning, "Failed to locate UserInputService::WindowInputState / CurrentTextBox.");
		Globals::offsets.add("WindowInputState", "UserInputService", 0, "unsigned __int64");
		Globals::offsets.add("CurrentTextBox", "WindowInputState", 0, "unsigned __int64");
		Globals::offsets.add("CapsLock", "WindowInputState", 0, "bool");
	}
	else
	{
		uintptr_t currentText = Globals::offsets.get("CurrentTextBox", "WindowInputState").value;
		if (currentText >= 0x8)
		{
			Globals::offsets.add("CapsLock", "WindowInputState", currentText - 0x8, "bool");
		}
		else
		{
			Globals::offsets.add("CapsLock", "WindowInputState", 0, "bool");
		}
	}

	uintptr_t workspace = Roblox::FindFirstChild(Globals::dataModel, "Workspace");
	uintptr_t decal = Roblox::FindFirstChild(workspace, "Decal");

	Helper::DoBasicScan(BasicScanConfig<string>(
		"Decal_Texture",
		"Textures",
		{ decal },
		{ "rbxassetid://73879578225090" }
	));

	uintptr_t texture = Roblox::FindFirstChild(workspace, "Texture");

	Helper::DoBasicScan(BasicScanConfig<string>(
		"Texture_Texture",
		"Textures",
		{ texture },
		{ "rbxassetid://73879578225090" }
	));
}
