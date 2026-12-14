#include "conversation/TalkTrackTemplates.h"

namespace ic {

const QVector<TalkTrackTemplate> &firstRoundQuestions()
{
    // Category is stable across wording edits, imports and opportunity changes.
    static const QVector<TalkTrackTemplate> templates{
        {"first_round.intro", "Introduction",
         "Tell me about yourself.",
         "Start with what you do now. Pick one turning point that explains why you’re here.",
         {"Walk me through your resume.", "Give me a quick overview of your background."}},
        {"first_round.firm", "Firm fit",
         "Why do you want to work at our firm?",
         "Name something specific about the team’s work and connect it to an experience of your own.",
         {"Why this firm?", "What attracted you to our team?"}},
        {"first_round.role", "Motivation",
         "Why are you interested in this role, and why now?",
         "What part of your last role made you want to do more of this work?",
         {"Why this role?", "Why are you looking to make a move?"}},
        {"first_round.strength", "Strengths",
         "What’s your greatest strength? Can you give me an example?",
         "Choose a skill a teammate would recognize. Show how you used it and who benefited.",
         {"What is your greatest strength?", "What would your manager say you do best?"}},
        {"first_round.growth", "Development",
         "What’s one weakness you’re actively working on?",
         "Describe a real cost, the habit you changed, and what you still need to improve.",
         {"What is your biggest weakness?", "What is your greatest weakness?", "Where do you need to improve?"}},
        {"first_round.failure", "Failure",
         "Tell me about a time you experienced failure. What did you learn?",
         "What did you get wrong? Add the consequence, how you owned it, and what you changed next time.",
         {"Tell me about a time you experienced failure.", "Tell me about a time you failed.",
          "Tell me about a mistake you made at work."}},
        {"first_round.feedback", "Feedback",
         "Tell me about a time you received difficult feedback. How did you respond?",
         "What did someone tell you, what did you change, and how did they notice the difference?",
         {"How do you handle constructive criticism?", "Tell me about a time you received critical feedback."}},
        {"first_round.conflict", "Teamwork",
         "Tell me about a time you disagreed with a teammate. How did you resolve it?",
         "Explain both views fairly. What did you say or do that helped the team reach a decision?",
         {"Tell me about a conflict with a coworker.", "How do you handle disagreements on a team?"}},
        {"first_round.ownership", "Initiative",
         "Tell me about a time you took the lead without being asked.",
         "What gap did you spot? Explain how you got others involved and what happened.",
         {"Tell me about a time you showed leadership.", "Give me an example of taking initiative."}},
        {"first_round.pressure", "Prioritization",
         "Tell me about a time you had competing deadlines. How did you prioritize?",
         "Name the competing requests, the trade-off you made, and who you kept informed.",
         {"How do you manage conflicting priorities?", "Tell me about a time you worked under pressure."}},
    };
    return templates;
}

const TalkTrackTemplate *talkTrackTemplate(const QString &category)
{
    for (const auto &entry : firstRoundQuestions()) {
        if (entry.category == category)
            return &entry;
    }
    return nullptr;
}

bool incompleteTalkTrack(const QString &category, const QString &spoken)
{
    return (spoken.trimmed().isEmpty() && talkTrackTemplate(category))
        || spoken.contains(QStringLiteral("[fill in"), Qt::CaseInsensitive);
}

} // namespace ic
