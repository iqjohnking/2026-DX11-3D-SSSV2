#include "UI/Pause/PauseMenu.h"

#include <algorithm>
#include <utility>

#include "Input/InputActions.h"

PauseMenu::PauseMenu() = default;

PauseMenu::~PauseMenu() = default;

// ===== 準備 =====

bool PauseMenu::Initialize(std::string& error)
{
    if (!PauseMenuDataLoader::Load(m_Definition, error)) return false;

    return m_View.Initialize(error);
}

// ===== 開始 =====

void PauseMenu::Open(int authoredShadowQuality)
{
    m_AuthoredShadowQuality = authoredShadowQuality;
    m_Screen = Screen::MainMenu;
    m_SelectedMain = m_SelectedOption = m_SelectedColumn = 0;
    m_Page = PreferencePage::Camera;
    m_IsCapturing = false;
    m_ControlsNotice = {};
    m_ControlsRibbonProgress = 0.0f;
    m_IsConfirmYes = false;
    m_IsHudVisible = true;
}

// ===== 毎フレーム =====

PauseMenu::Command PauseMenu::Update(const InputActions& input, const PlayerPreferencesData& current,
    PlayerPreferencesData& outProposed, int maxResolution, float realDeltaTime)
{
    if (!IsOpen()) return Command::None;

    UpdateControlsRibbon(realDeltaTime);
    // 入力待ちでは決定・戻るのキーも割り当ての候補になるため、ほかの操作より先に見る。
    if (m_IsCapturing) return UpdateCapture(input, current, outProposed);

    const bool isPause = input.IsPressed(InputAction::Pause);
    const bool isBack = input.IsPressed(InputAction::MenuBack);
    const bool isConfirm = input.IsPressed(InputAction::MenuConfirm);
    if (IsPhotoMode())
    {
        if (isPause || isBack)
        {
            m_Screen = Screen::MainMenu;
            return Command::EndPhoto;
        }
        if (input.IsPressed(InputAction::MenuToggleHud))
        {
            m_IsHudVisible = !m_IsHudVisible;
        }
        return Command::None;
    }
    // + はサブページからもゲームへ戻る。Esc は戻ると重なるので、各画面の戻るとして扱う。
    if (isPause && !isBack)
    {
        Close();
        return Command::Resume;
    }
    // 正の側から負の側を引く。両方押したときは打ち消し合って 0。
    const int vertical = static_cast<int>(input.IsPressed(InputAction::MenuDown)) - static_cast<int>(input.IsPressed(InputAction::MenuUp));
    const int horizontal = static_cast<int>(input.IsPressed(InputAction::MenuRight)) - static_cast<int>(input.IsPressed(InputAction::MenuLeft));
    if (m_Screen == Screen::MainMenu)
    {
        if (isBack)
        {
            Close();
            return Command::Resume;
        }
        const int count = static_cast<int>(std::size(kPauseMenuMainItems));
        m_SelectedMain = (m_SelectedMain + count + vertical) % count;
        if (!isConfirm) return Command::None;

        switch (kPauseMenuMainItems[m_SelectedMain].Action)
        {
        case PauseMenuMainAction::Photo:
            // 画面は変えない。Game が開始できたときに EnterPhotoMode を呼ぶ。
            return Command::BeginPhoto;
        case PauseMenuMainAction::Options:
            m_Page = PreferencePage::Camera;
            m_SelectedOption = 0;
            m_Screen = Screen::Options;
            break;
        case PauseMenuMainAction::Resume:
            Close();
            return Command::Resume;
        case PauseMenuMainAction::Title:
            m_IsConfirmYes = false;
            m_Screen = Screen::ConfirmTitle;
            break;
        }
        return Command::None;
    }
    if (m_Screen == Screen::Options)
    {
        if (isBack)
        {
            m_Screen = Screen::MainMenu;
            return Command::None;
        }
        const int pageDirection = static_cast<int>(input.IsPressed(InputAction::MenuNextPage)) - static_cast<int>(input.IsPressed(InputAction::MenuPreviousPage));
        if (pageDirection)
        {
            m_Page = static_cast<PreferencePage>(std::clamp(static_cast<int>(m_Page) + pageDirection,
                0, static_cast<int>(PreferencePage::Count) - 1));
            m_SelectedOption = m_SelectedColumn = 0;
            m_ControlsNotice = {};
        }
        if (m_Page == PreferencePage::Controls) return UpdateControls(input, vertical, horizontal, isConfirm);

        const std::vector<const PreferenceOption*> options = GetPageOptions();
        if (options.empty()) return Command::None;

        const int count = static_cast<int>(options.size());
        m_SelectedOption = (m_SelectedOption + count + vertical) % count;
        const PreferenceOption* option = options[static_cast<std::size_t>(m_SelectedOption)];
        if (!option || !option->Binding) return Command::None;

        const PreferenceBinding& binding = *option->Binding;
        if (horizontal)
        {
            const float value = PlayerPreferences::GetDisplayValue(current, binding, m_AuthoredShadowQuality);
            float changed = std::clamp(value + static_cast<float>(horizontal) * option->Step, option->Minimum, option->Maximum);
            if (binding.Choice == &PlayerPreferencesData::Resolution && changed > static_cast<float>(maxResolution))
            {
                changed = static_cast<float>(maxResolution);
            }
            if (binding.Toggle)
            {
                changed = (value == 0.0f) ? 1.0f : 0.0f;
            }
            outProposed = current;
            PlayerPreferences::SetValue(outProposed, binding, changed);
            return Command::PreferencesChanged;
        }
        if (input.IsPressed(InputAction::MenuResetItem))
        {
            m_IsConfirmYes = false;
            m_Screen = Screen::ConfirmResetItem;
        }
        else if (input.IsPressed(InputAction::MenuResetPage))
        {
            m_IsConfirmYes = false;
            m_Screen = Screen::ConfirmResetPage;
        }
        return Command::None;
    }
    if (isBack)
    {
        m_Screen = (m_Screen == Screen::ConfirmTitle) ? Screen::MainMenu : Screen::Options;
        return Command::None;
    }
    if (horizontal)
    {
        m_IsConfirmYes = horizontal < 0;
    }
    else if (vertical)
    {
        m_IsConfirmYes = !m_IsConfirmYes;
    }
    if (!isConfirm) return Command::None;

    const Screen previous = m_Screen;
    m_Screen = (previous == Screen::ConfirmTitle) ? Screen::MainMenu : Screen::Options;
    if (!m_IsConfirmYes) return Command::None;

    if (previous == Screen::ConfirmTitle)
    {
        Close();
        return Command::ReturnToTitle;
    }
    const PlayerPreferencesData defaults;
    outProposed = current;
    if (m_Page == PreferencePage::Controls)
    {
        m_ControlsNotice = {};
        if (previous == Screen::ConfirmResetPage)
        {
            outProposed.Controls = defaults.Controls;
        }
        else
        {
            // 既定の入力を別の操作が使っていれば、変更と同じく入れ替える。
            const RebindableAction action = static_cast<RebindableAction>(m_SelectedOption);
            for (int column = 0; column < static_cast<int>(BindingDevice::Count); ++column)
            {
                const BindingDevice device = static_cast<BindingDevice>(column);
                const std::uint32_t value = defaults.Controls.Get(action, device);
                RebindableAction swapped = action;
                if (value == 0)
                {
                    outProposed.Controls.Set(action, device, 0);
                }
                else if (ControlBindings::Assign(outProposed.Controls, action, device, value, swapped) == ControlBindings::AssignResult::Reserved &&
                    ControlBindings::IsEditable(action, device))
                {
                    // 組み合わせボタンを変えていると、既定の入力へ戻せないことがある。
                    m_ControlsNotice = {PauseControlsNotice::Kind::Reserved};
                }
            }
        }
        return Command::PreferencesChanged;
    }
    const std::vector<const PreferenceOption*> options = GetPageOptions();
    for (std::size_t index = 0; index < options.size(); ++index)
    {
        if (previous == Screen::ConfirmResetItem && static_cast<int>(index) != m_SelectedOption)
        {
            continue;
        }
        if (!options[index] || !options[index]->Binding)
        {
            continue;
        }
        const PreferenceBinding& binding = *options[index]->Binding;
        PlayerPreferences::SetValue(outProposed, binding, PlayerPreferences::GetValue(defaults, binding));
    }
    return Command::PreferencesChanged;
}

void PauseMenu::Draw(Renderer& renderer, const PlayerPreferencesData& preferences, const UiTextData& texts, GamepadIcons& icons, int maxResolution)
{
    if (!IsOpen()) return;

    PauseMenuViewState state;
    state.Screen = m_Screen;
    state.Page = m_Page;
    state.SelectedMain = m_SelectedMain;
    state.SelectedOption = m_SelectedOption;
    state.AuthoredShadowQuality = m_AuthoredShadowQuality;
    state.MaxResolution = maxResolution;
    state.IsConfirmYes = m_IsConfirmYes;
    state.IsHudVisible = m_IsHudVisible;
    state.SelectedColumn = m_SelectedColumn;
    state.IsCapturing = m_IsCapturing;
    state.ControlsNotice = m_ControlsNotice;
    state.ControlsRibbonProgress = m_ControlsRibbonProgress;
    state.Message = m_Message;
    state.PageOptions = GetPageOptions();
    m_View.Draw(renderer, m_Definition, state, preferences, texts, icons);
}

// ===== 終了 =====

void PauseMenu::Shutdown() { Close(); }

void PauseMenu::Close()
{
    m_Screen = Screen::Closed;
    m_IsCapturing = false;
    m_IsHudVisible = true;
    m_Message.clear();
}

// ===== 細部 =====

void PauseMenu::EnterPhotoMode()
{
    if (m_Screen == Screen::MainMenu)
    {
        m_Screen = Screen::PhotoMode;
    }
}

void PauseMenu::UpdateControlsRibbon(float realDeltaTime)
{
    // リセットの確認中は操作ページの上に重なるので、縦のまま保つ。
    const bool isControlsShown = m_Page == PreferencePage::Controls && (m_Screen == Screen::Options ||
        m_Screen == Screen::ConfirmResetItem || m_Screen == Screen::ConfirmResetPage);
    const float step = realDeltaTime / m_Definition.Style.ControlsRibbonSeconds;
    m_ControlsRibbonProgress = std::clamp(m_ControlsRibbonProgress + (isControlsShown ? step : -step), 0.0f, 1.0f);
}

PauseMenu::Command PauseMenu::UpdateControls(const InputActions& input, int vertical, int horizontal, bool isConfirm)
{
    const int rowCount = static_cast<int>(RebindableAction::Count);
    const int columnCount = static_cast<int>(BindingDevice::Count);
    if (vertical || horizontal)
    {
        m_ControlsNotice = {};
    }
    m_SelectedOption = (m_SelectedOption + rowCount + vertical) % rowCount;
    // 未実装の行は飛ばす。動かしていないときは下へ送る。
    while (ControlBindings::GetAction(static_cast<RebindableAction>(m_SelectedOption)).IsUnimplemented)
    {
        m_SelectedOption = (m_SelectedOption + rowCount + (vertical < 0 ? -1 : 1)) % rowCount;
    }
    if (horizontal)
    {
        // 変えられない列は飛ばす。端では止める。
        int column = m_SelectedColumn + horizontal;
        while (column >= 0 && column < columnCount &&
            !ControlBindings::IsEditable(static_cast<RebindableAction>(m_SelectedOption), static_cast<BindingDevice>(column)))
        {
            column += horizontal;
        }
        if (column >= 0 && column < columnCount) m_SelectedColumn = column;
    }
    ClampControlsColumn();
    if (isConfirm)
    {
        m_ControlsNotice = {};
        m_IsCapturing = true;
    }
    else if (input.IsPressed(InputAction::MenuResetItem))
    {
        m_IsConfirmYes = false;
        m_Screen = Screen::ConfirmResetItem;
    }
    else if (input.IsPressed(InputAction::MenuResetPage))
    {
        m_IsConfirmYes = false;
        m_Screen = Screen::ConfirmResetPage;
    }
    return Command::None;
}

PauseMenu::Command PauseMenu::UpdateCapture(const InputActions& input, const PlayerPreferencesData& current,
    PlayerPreferencesData& outProposed)
{
    // Esc と + は割り当てられないので取り消しに使う。B は手把の候補なので戻るにしない。
    if (input.IsPressed(InputAction::Pause))
    {
        m_IsCapturing = false;
        return Command::None;
    }
    const BindingDevice device = static_cast<BindingDevice>(m_SelectedColumn);
    const std::optional<std::uint32_t> pressed = input.GetPressedBindingInput(device);
    if (!pressed) return Command::None;

    m_IsCapturing = false;
    const RebindableAction action = static_cast<RebindableAction>(m_SelectedOption);
    outProposed = current;
    RebindableAction swapped = action;
    switch (ControlBindings::Assign(outProposed.Controls, action, device, *pressed, swapped))
    {
    case ControlBindings::AssignResult::Unchanged:
        return Command::None;
    case ControlBindings::AssignResult::Reserved:
        m_ControlsNotice = {PauseControlsNotice::Kind::Reserved};
        return Command::None;
    case ControlBindings::AssignResult::Swapped:
        m_ControlsNotice = {PauseControlsNotice::Kind::Swapped, swapped};
        break;
    case ControlBindings::AssignResult::Assigned:
        break;
    }
    return Command::PreferencesChanged;
}

void PauseMenu::ClampControlsColumn()
{
    const RebindableAction action = static_cast<RebindableAction>(m_SelectedOption);
    while (m_SelectedColumn > 0 && !ControlBindings::IsEditable(action, static_cast<BindingDevice>(m_SelectedColumn)))
    {
        --m_SelectedColumn;
    }
    // 左に変えられる列がなければ右へ送る。
    while (m_SelectedColumn < static_cast<int>(BindingDevice::Count) - 1 &&
        !ControlBindings::IsEditable(action, static_cast<BindingDevice>(m_SelectedColumn)))
    {
        ++m_SelectedColumn;
    }
}

std::vector<const PreferenceOption*> PauseMenu::GetPageOptions() const
{
    std::vector<const PreferenceOption*> result;
    for (const PreferenceOption& option : m_Definition.Options)
    {
        if (option.Binding && option.Binding->Page == m_Page)
        {
            result.push_back(&option);
        }
    }
    return result;
}
