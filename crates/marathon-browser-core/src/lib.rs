//! The contract between a browser engine adapter and the rest of the
//! browser: which events an engine may report for a tab, and in which
//! order.
//!
//! The engine loads, renders and stores the page. An adapter reports what
//! the engine did as a [`TabEvent`], and [`TabState::apply`] either gives
//! the tab's next state or says the event cannot follow the last one. The
//! events are the ones Pacific's web view already reports
//! (`LoadRequest::Status`, `TerminationReason` and `active` in
//! `apps/pacific/webview/src`); nothing here names an engine.

use std::fmt;

/// Whether the tab is the one the person is looking at.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum Visibility {
    Foreground,
    Background,
}

/// The tab's renderer process and what it is doing.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum RendererState {
    /// Running, with no navigation in flight.
    Idle,
    /// Running, with a navigation in flight.
    Loading,
    /// Let go to save memory. The tab's history stays with the engine.
    Discarded,
    /// Ended without being asked to.
    Crashed,
}

/// A tab as its engine adapter has reported it. Change it only through
/// [`TabState::apply`].
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum TabState {
    Open {
        visibility: Visibility,
        renderer: RendererState,
    },
    Closed,
}

/// What an engine adapter reports about a tab.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub enum TabEvent {
    /// A navigation began. One already in flight is superseded.
    NavigationStarted,
    NavigationSucceeded,
    /// The engine gave up on the navigation and shows its own error page.
    NavigationFailed,
    /// The navigation was cancelled before it finished.
    NavigationStopped,
    Backgrounded,
    Foregrounded,
    Discarded,
    RendererCrashed,
    /// A new renderer started for a discarded or crashed tab, and reloads it.
    RendererRestarted,
    Closed,
}

/// The engine adapter reported an event that cannot follow the tab's state.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct TransitionError {
    /// The state the tab stays in.
    pub from: TabState,
    /// The event that was refused.
    pub event: TabEvent,
}

impl fmt::Display for TransitionError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "{:?} cannot follow {:?}", self.event, self.from)
    }
}

impl std::error::Error for TransitionError {}

impl TabState {
    /// A new tab: its renderer runs and has loaded nothing.
    pub const fn new(visibility: Visibility) -> Self {
        Self::Open {
            visibility,
            renderer: RendererState::Idle,
        }
    }

    /// The state after `event`, or an error that leaves `self` as it was.
    pub fn apply(self, event: TabEvent) -> Result<Self, TransitionError> {
        use RendererState::{Crashed, Discarded, Idle, Loading};
        use Visibility::{Background, Foreground};

        let rejected = TransitionError { from: self, event };
        let Self::Open {
            visibility,
            renderer,
        } = self
        else {
            return Err(rejected);
        };
        let open = |visibility, renderer| {
            Ok(Self::Open {
                visibility,
                renderer,
            })
        };
        match (event, visibility, renderer) {
            (TabEvent::Closed, _, _) => Ok(Self::Closed),
            (TabEvent::Backgrounded, Foreground, _) => open(Background, renderer),
            (TabEvent::Foregrounded, Background, _) => open(Foreground, renderer),
            (TabEvent::NavigationStarted, _, Idle | Loading)
            | (TabEvent::RendererRestarted, _, Discarded | Crashed) => open(visibility, Loading),
            (
                TabEvent::NavigationSucceeded
                | TabEvent::NavigationFailed
                | TabEvent::NavigationStopped,
                _,
                Loading,
            ) => open(visibility, Idle),
            // The tab in front is never discarded (pacific-core's lifecycle policy).
            (TabEvent::Discarded, Background, Idle | Loading) => open(visibility, Discarded),
            (TabEvent::RendererCrashed, _, Idle | Loading) => open(visibility, Crashed),
            _ => Err(rejected),
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use RendererState::{Crashed, Discarded, Idle, Loading};
    use Visibility::{Background, Foreground};

    const fn open(visibility: Visibility, renderer: RendererState) -> TabState {
        TabState::Open {
            visibility,
            renderer,
        }
    }

    #[test]
    fn a_navigation_ends_by_succeeding_failing_or_being_stopped() {
        let loading = TabState::new(Foreground).apply(TabEvent::NavigationStarted);
        assert_eq!(loading, Ok(open(Foreground, Loading)));
        for end in [
            TabEvent::NavigationSucceeded,
            TabEvent::NavigationFailed,
            TabEvent::NavigationStopped,
        ] {
            assert_eq!(
                open(Foreground, Loading).apply(end),
                Ok(open(Foreground, Idle))
            );
        }
    }

    #[test]
    fn a_new_navigation_supersedes_the_one_in_flight() {
        assert_eq!(
            open(Foreground, Loading).apply(TabEvent::NavigationStarted),
            Ok(open(Foreground, Loading))
        );
    }

    #[test]
    fn an_end_without_a_navigation_in_flight_is_rejected() {
        let idle = TabState::new(Foreground);
        assert_eq!(
            idle.apply(TabEvent::NavigationStopped),
            Err(TransitionError {
                from: idle,
                event: TabEvent::NavigationStopped
            })
        );
    }

    #[test]
    fn a_tab_loads_the_same_in_the_background() {
        let tab = TabState::new(Background).apply(TabEvent::NavigationStarted);
        assert_eq!(tab, Ok(open(Background, Loading)));
        assert_eq!(
            open(Background, Loading).apply(TabEvent::Foregrounded),
            Ok(open(Foreground, Loading))
        );
        assert!(open(Background, Loading)
            .apply(TabEvent::Backgrounded)
            .is_err());
    }

    #[test]
    fn only_a_background_tab_is_discarded_and_a_restart_reloads_it() {
        assert!(open(Foreground, Idle).apply(TabEvent::Discarded).is_err());
        assert_eq!(
            open(Background, Idle).apply(TabEvent::Discarded),
            Ok(open(Background, Discarded))
        );
        assert!(open(Background, Discarded)
            .apply(TabEvent::NavigationStarted)
            .is_err());
        assert_eq!(
            open(Background, Discarded).apply(TabEvent::RendererRestarted),
            Ok(open(Background, Loading))
        );
    }

    #[test]
    fn a_crashed_renderer_restarts_into_a_load() {
        assert_eq!(
            open(Foreground, Loading).apply(TabEvent::RendererCrashed),
            Ok(open(Foreground, Crashed))
        );
        assert_eq!(
            open(Foreground, Crashed).apply(TabEvent::RendererRestarted),
            Ok(open(Foreground, Loading))
        );
    }

    #[test]
    fn a_closed_tab_accepts_nothing() {
        assert_eq!(
            open(Background, Crashed).apply(TabEvent::Closed),
            Ok(TabState::Closed)
        );
        assert!(TabState::Closed.apply(TabEvent::RendererRestarted).is_err());
        assert!(TabState::Closed.apply(TabEvent::Closed).is_err());
    }
}
