#if defined(LOCALIZE)

#include "translation_manager_impl.h"
#include "traducao_doug.h"

TranslationManager &TranslationManager::GetInstance()
{
    static TranslationManager singleton;
    return singleton;
}

std::unordered_set<std::string> TranslationManager::GetAvailableLanguages()
{
    return impl->GetAvailableLanguages();
}

void TranslationManager::SetLanguage( const std::string &language_code )
{
    impl->SetLanguage( language_code );
}

std::string TranslationManager::GetCurrentLanguage() const
{
    return impl->GetCurrentLanguage();
}

void TranslationManager::LoadDocuments( const std::vector<std::string> &files )
{
    impl->LoadDocuments( files );
}

const char *TranslationManager::Translate( const std::string &message ) const
{
    return Translate( message.c_str() );
}

const char *TranslationManager::Translate( const char *message ) const
{
    // Doug Edition: a tradução do próprio jogador vem antes da do jogo.
    if( const char *doug = traducao_doug::buscar( nullptr, message ) ) {
        return doug;
    }
    return impl->Translate( message );
}

const char *TranslationManager::TranslatePlural( const char *singular, const char *plural,
        std::size_t n ) const
{
    if( const char *doug = traducao_doug::buscar_plural( nullptr, singular, plural, n ) ) {
        return doug;
    }
    return impl->TranslatePlural( singular, plural, n );
}

const char *TranslationManager::TranslateWithContext( const char *context,
        const char *message ) const
{
    if( const char *doug = traducao_doug::buscar( context, message ) ) {
        return doug;
    }
    return impl->TranslateWithContext( context, message );
}

const char *TranslationManager::TranslatePluralWithContext( const char *context,
        const char *singular,
        const char *plural, std::size_t n ) const
{
    if( const char *doug = traducao_doug::buscar_plural( context, singular, plural, n ) ) {
        return doug;
    }
    return impl->TranslatePluralWithContext( context, singular, plural, n );
}

#endif // defined(LOCALIZE)
