//! Backend-neutral browser domain types shared by native engine adapters.
//!
//! This crate deliberately does not render pages or perform network requests.
//! WPE WebKit and Chromium remain authoritative for DOM, JavaScript, TLS,
//! cookies, cache, storage, and navigation execution.

use std::fmt;

#[derive(Clone, Copy, Debug, Eq, Hash, PartialEq)]
pub struct SessionId(pub u64);

#[derive(Clone, Copy, Debug, Eq, Hash, PartialEq)]
pub struct TabId(pub u64);

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum ProfileKind {
    Persistent,
    Ephemeral,
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum EngineKind {
    PacificWpe,
    BerryChromium,
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum CapabilityState {
    Supported,
    Unsupported,
    Unavailable,
}

#[derive(Clone, Debug, Eq, PartialEq)]
pub struct Capability {
    pub state: CapabilityState,
    pub reason: Option<String>,
}

impl Capability {
    #[must_use]
    pub fn supported() -> Self {
        Self { state: CapabilityState::Supported, reason: None }
    }

    #[must_use]
    pub fn unsupported(reason: impl Into<String>) -> Self {
        Self { state: CapabilityState::Unsupported, reason: Some(reason.into()) }
    }

    #[must_use]
    pub fn unavailable(reason: impl Into<String>) -> Self {
        Self { state: CapabilityState::Unavailable, reason: Some(reason.into()) }
    }
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum TabLifecycle {
    Created,
    Loading,
    Interactive,
    Background,
    BackgroundLoading,
    Discarded,
    Crashed,
    Closed,
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum LifecycleEvent {
    NavigationStarted,
    FirstContentfulPaint,
    Backgrounded,
    Foregrounded,
    Discarded,
    RendererCrashed,
    RendererRestarted,
    Closed,
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum TransitionError {
    InvalidTransition { from: TabLifecycle, event: LifecycleEvent },
}

impl fmt::Display for TransitionError {
    fn fmt(&self, formatter: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            Self::InvalidTransition { from, event } => {
                write!(formatter, "cannot apply {event:?} while tab is {from:?}")
            }
        }
    }
}

impl std::error::Error for TransitionError {}

#[derive(Clone, Debug, Eq, PartialEq)]
pub struct TabState {
    pub id: TabId,
    pub lifecycle: TabLifecycle,
    pub engine: EngineKind,
    pub profile: ProfileKind,
    pub url: Option<String>,
    pub title: Option<String>,
}

impl TabState {
    #[must_use]
    pub fn new(id: TabId, engine: EngineKind, profile: ProfileKind) -> Self {
        Self {
            id,
            lifecycle: TabLifecycle::Created,
            engine,
            profile,
            url: None,
            title: None,
        }
    }

    /// Apply a native-engine lifecycle event, rejecting impossible transitions.
    pub fn transition(&mut self, event: LifecycleEvent) -> Result<TabLifecycle, TransitionError> {
        use LifecycleEvent as E;
        use TabLifecycle as S;

        let next = match (self.lifecycle, event) {
            (S::Created, E::NavigationStarted)
            | (S::Discarded, E::RendererRestarted)
            | (S::Crashed, E::RendererRestarted) => S::Loading,
            (S::Loading, E::FirstContentfulPaint) => S::Interactive,
            (S::Loading, E::Backgrounded) => S::BackgroundLoading,
            (S::Interactive, E::NavigationStarted) => S::Loading,
            (S::Background, E::NavigationStarted) => S::BackgroundLoading,
            (S::BackgroundLoading, E::NavigationStarted) => S::BackgroundLoading,
            (S::Interactive, E::Backgrounded) => S::Background,
            (S::Background, E::Foregrounded) => S::Interactive,
            (S::BackgroundLoading, E::Foregrounded) => S::Loading,
            (S::BackgroundLoading, E::FirstContentfulPaint) => S::Background,
            (S::Interactive, E::Discarded)
            | (S::Background, E::Discarded)
            | (S::BackgroundLoading, E::Discarded) => S::Discarded,
            (S::Created, E::RendererCrashed)
            | (S::Loading, E::RendererCrashed)
            | (S::Interactive, E::RendererCrashed)
            | (S::Background, E::RendererCrashed)
            | (S::BackgroundLoading, E::RendererCrashed) => S::Crashed,
            (S::Created, E::Closed)
            | (S::Loading, E::Closed)
            | (S::Interactive, E::Closed)
            | (S::Background, E::Closed)
            | (S::BackgroundLoading, E::Closed)
            | (S::Discarded, E::Closed)
            | (S::Crashed, E::Closed) => S::Closed,
            (from, event) => {
                return Err(TransitionError::InvalidTransition { from, event });
            }
        };
        self.lifecycle = next;
        Ok(next)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn tab_lifecycle_tracks_navigation_and_backgrounding() {
        let mut tab = TabState::new(TabId(7), EngineKind::PacificWpe, ProfileKind::Persistent);
        assert_eq!(
            tab.transition(LifecycleEvent::NavigationStarted),
            Ok(TabLifecycle::Loading)
        );
        assert_eq!(
            tab.transition(LifecycleEvent::FirstContentfulPaint),
            Ok(TabLifecycle::Interactive)
        );
        assert_eq!(
            tab.transition(LifecycleEvent::Backgrounded),
            Ok(TabLifecycle::Background)
        );
        assert_eq!(
            tab.transition(LifecycleEvent::Foregrounded),
            Ok(TabLifecycle::Interactive)
        );
    }

    #[test]
    fn background_navigation_keeps_loading_state_until_first_paint() {
        let mut tab = TabState::new(TabId(10), EngineKind::PacificWpe, ProfileKind::Persistent);
        assert_eq!(
            tab.transition(LifecycleEvent::NavigationStarted),
            Ok(TabLifecycle::Loading)
        );
        assert_eq!(
            tab.transition(LifecycleEvent::Backgrounded),
            Ok(TabLifecycle::BackgroundLoading)
        );
        assert_eq!(
            tab.transition(LifecycleEvent::FirstContentfulPaint),
            Ok(TabLifecycle::Background)
        );
        assert_eq!(
            tab.transition(LifecycleEvent::Foregrounded),
            Ok(TabLifecycle::Interactive)
        );
    }

    #[test]
    fn invalid_transition_is_rejected_without_mutating_state() {
        let mut tab = TabState::new(TabId(8), EngineKind::BerryChromium, ProfileKind::Ephemeral);
        let error = tab.transition(LifecycleEvent::FirstContentfulPaint);
        assert!(matches!(
            error,
            Err(TransitionError::InvalidTransition { .. })
        ));
        assert_eq!(tab.lifecycle, TabLifecycle::Created);
    }

    #[test]
    fn crashed_renderer_can_restart_but_closed_tab_cannot() {
        let mut tab = TabState::new(TabId(9), EngineKind::PacificWpe, ProfileKind::Persistent);
        assert_eq!(
            tab.transition(LifecycleEvent::RendererCrashed),
            Ok(TabLifecycle::Crashed)
        );
        assert_eq!(
            tab.transition(LifecycleEvent::RendererRestarted),
            Ok(TabLifecycle::Loading)
        );
        assert_eq!(
            tab.transition(LifecycleEvent::Closed),
            Ok(TabLifecycle::Closed)
        );
        assert!(tab.transition(LifecycleEvent::RendererRestarted).is_err());
    }
}
