#pragma once
// Read-only 1.15-style acceptance derived from verified scenario culture
// traits, real Phase B POP identities and the active Phase C P2 law.
// No independent POP headcount, province identity or migration economy.
namespace vic25::phasec {
inline void IntegratedWorld::p2_seed_culture(P2CultureTraits culture) {
    ensure(stage_==-1&&commit_id_==0&&!culture.culture.empty()&&
           !culture.heritages.empty()&&!culture.languages.empty()&&
           !p2_cultures_.contains(culture.culture),
           "P2 culture requires explicit heritage and language evidence");
    p2_cultures_.emplace(culture.culture,std::move(culture));
}
inline void IntegratedWorld::p2_seed_religion(P2ReligionTraits religion) {
    ensure(stage_==-1&&commit_id_==0&&!religion.religion.empty()&&
           !p2_religions_.contains(religion.religion),
           "P2 religion requires source-qualified identity");
    p2_religions_.emplace(religion.religion,std::move(religion));
}
inline void IntegratedWorld::p2_seed_national_identity(P2NationalIdentity nation) {
    ensure(stage_==-1&&commit_id_==0&&!nation.country.empty()&&
           governments_.contains(nation.country)&&
           !nation.primary_cultures.empty()&&
           !p2_national_identities_.contains(nation.country),
           "P2 identity missing sovereign or primary culture");
    for(const auto& id:nation.primary_cultures)
        ensure(p2_cultures_.contains(id),
               "P2 primary culture must have sourced trait metadata");
    for(const auto& id:nation.state_religions)
        ensure(p2_religions_.contains(id),
               "P2 state religion must have sourced trait metadata");
    p2_national_identities_.emplace(nation.country,std::move(nation));
}
// The law can temporarily replace a country's authored religious reference.
// Never synthesize an atheist identity in an older scenario without one.
inline const std::set<std::string>& p2_religious_references(
        const P2NationalIdentity& nation,const std::optional<std::string>& law,
        const std::map<std::string,P2ReligionTraits>& religions) {
    static const std::set<std::string> atheist{"atheist"};
    if(law=="state_atheism"&&religions.contains("atheist"))return atheist;
    return nation.state_religions;
}
inline std::optional<P2AcceptanceView> IntegratedWorld::p2_acceptance(
        const std::string& country,Id slice,const std::string& region)const {
    if(!people_.has_slice(slice)||!governments_.contains(country))
        return std::nullopt;
    const auto law=p2_selected_law(country,"citizenship");
    if(!law)return std::nullopt;
    // Use authored 1.15 direct citizenship terms, not the duplicate compact
    // catalogue or generic projection of unrelated national/local laws.
    using CulturalTerms=std::map<std::string_view,std::int64_t>;
    static const auto cultural_sources=[] {
        std::map<std::string_view,CulturalTerms> sources;
        for(const auto& row:p2_catalog_115().modifiers) {
            if(row.boolean||row.institution||row.sponsor||
               !row.source_id.starts_with("law_")||
               !row.key.starts_with("country_acceptance_")||
               row.key=="country_acceptance_not_homeland_add")continue;
            const auto* entry=p2_catalog_law(row.source_id);
            if(!entry||entry->group!="citizenship")continue;
            auto& term=sources[row.source_id][row.key];
            term=phaseb::add_checked(term,static_cast<std::int64_t>(
                std::llround(row.value)));
        }
        return sources;
    }();
    constexpr auto primary_key="country_acceptance_primary_culture_add";
    const auto source=cultural_sources.find(p2_catalog_canonical_choice(*law));
    // A missing authored source is Unsupported, never a fabricated score 0.
    if(source==cultural_sources.end()||!source->second.contains(primary_key))
        return std::nullopt;
    const auto culture_modifier=[&](std::string_view key)->std::int64_t {
        const auto term=source->second.find(key);
        return term==source->second.end()?0:term->second;
    };
    const auto national=p2_national_identities_.find(country);
    if(national==p2_national_identities_.end())return std::nullopt;
    const auto& pop=people_.demographic(
        people_.slice(slice).key.demographic);
    // The omitted location keeps the historical current-residence query.
    // A prospective move must name a real region in the evaluating country.
    if(!region.empty()&&(!sovereignty_.contains(region)||sovereignty_.at(region)!=country))
        return std::nullopt;
    const auto& location=region.empty()?pop.region:region;
    const auto culture=p2_cultures_.find(pop.culture);
    if(culture==p2_cultures_.end())return std::nullopt;
    const auto& evidence=culture->second;
    constexpr const char* heritage_exact="country_acceptance_shared_heritage_trait_add";
    constexpr const char* heritage_family="country_acceptance_shared_heritage_trait_group_add";
    constexpr const char* heritage_neither="country_acceptance_no_shared_heritage_trait_add";
    const auto racialized_subjecthood=[&](const char* key) {
        return p2_active_national_enactment_points(
            country,"amendment_racialized_subjecthood",key)/1'000'000;
    };
    const auto exact_heritage_change=racialized_subjecthood(heritage_exact);
    const auto family_heritage_change=racialized_subjecthood(heritage_family);
    const auto unrelated_heritage_change=phaseb::add_checked(
        racialized_subjecthood(heritage_neither),
        p2_active_national_enactment_points(
            country,"amendment_homestead_acts",heritage_neither)/1'000'000);
    const auto score_for=[&](const P2CultureTraits& primary)->std::int64_t {
        if(evidence.culture==primary.culture)
            return culture_modifier(primary_key);
        const auto shared=[](const auto& a,const auto& b) {
            for(const auto& x:a)if(b.contains(x))return true;
            return false;
        };
        auto points=std::int64_t{0};
        const auto match=[&](bool direct,bool related,
                             const std::string& exact,
                             const std::string& family,
                             const std::string& neither) {
            return culture_modifier(direct?exact:
                                   related?family:neither);
        };
        // Compare all traits against one primary at a time. An exact
        // heritage match cannot also receive its family/no-match modifier.
        if(shared(evidence.heritages,primary.heritages))
            points+=culture_modifier(heritage_exact)+exact_heritage_change;
        else if(shared(evidence.heritage_groups,primary.heritage_groups))
            points+=culture_modifier(heritage_family)+family_heritage_change;
        else
            points+=culture_modifier(heritage_neither)+unrelated_heritage_change;
        points+=match(shared(evidence.languages,primary.languages),
                      shared(evidence.language_groups,primary.language_groups),
             "country_acceptance_shared_language_trait_add",
             "country_acceptance_shared_language_trait_group_add",
             "country_acceptance_no_shared_language_trait_add");
        points+=shared(evidence.traditions,primary.traditions)?
              culture_modifier("country_acceptance_shared_tradition_trait_add"):
              culture_modifier("country_acceptance_no_shared_tradition_trait_add");
        if(evidence.homelands.contains(location))
            points+=culture_modifier("country_acceptance_homeland_add");
        return points;
    };
    bool found=false;
    std::int64_t score=0;
    for(const auto& primary:national->second.primary_cultures) {
        const auto it=p2_cultures_.find(primary);
        ensure(it!=p2_cultures_.end(),"P2 missing original primary culture");
        score=found?std::max(score,score_for(it->second)):
                      score_for(it->second);
        found=true;
    }
    if(!found)return std::nullopt;
    // The colonization row is independent of the citizenship homeland
    // points above. Use the same verified POP-region evidence, including
    // when a different country evaluates a migration candidate.
    if(evidence.homelands.contains(location)&&
       p2_selected_law(country,"colonization")==
           std::optional<std::string>("no_colonial_affairs")) {
        score=phaseb::add_checked(score,static_cast<std::int64_t>(std::llround(
            p2_catalog_raw_modifier("law_no_colonial_affairs",
                                    "country_acceptance_homeland_add"))));
    }
    const auto religion_law=p2_selected_law(country,"church_and_state");
    constexpr auto religion_border_amendment="amendment_migration_religious_restrictions";
    const bool active_restrictions=[&] {
        if(!p2_active_amendments_.contains(religion_border_amendment))return false;
        const auto& amendment=p2_amendments_.at(religion_border_amendment);
        const auto& parent=p2_laws_.at(amendment.law_id);
        if(parent.country!=country||parent.tier==P2NormTier::local_ordinance||
           (!parent.scope.empty()&&parent.scope!="national")||
           politics::bare_group(parent.domain)!="migration"||
           !politics::catalogue().has("migration",parent.base_choice)||
           !p2_is_active_base(amendment.law_id))return false;
        const auto* source=p2_catalog_amendment(religion_border_amendment);
        return source&&p2_catalog_amendment_applies(
            *source,politics::bare_law(parent.base_choice))&&
            (source->possible_country_tags.empty()||
             p2_catalog_list_contains(source->possible_country_tags,country));
    }();
    if(religion_law||active_restrictions) {
        const auto& references=p2_religious_references(
            national->second,religion_law,p2_religions_);
        const auto listed=references.contains(pop.religion);
        std::string_view branch;
        if(listed)branch="country_acceptance_state_religion_add";
        else if(const auto it=p2_religions_.find(pop.religion);it!=p2_religions_.end()) {
            bool religious_trait=false,religious_family=false;
            for(const auto& id:references) {
                const auto& primary=p2_religions_.at(id);
                for(const auto& t:it->second.traits)
                    if(primary.traits.contains(t))religious_trait=true;
                for(const auto& t:it->second.trait_groups)
                    if(primary.trait_groups.contains(t))religious_family=true;
            }
            branch=religious_trait?"country_acceptance_shared_religious_trait_add":
                religious_family?"country_acceptance_shared_religious_trait_group_add":
                                 "country_acceptance_no_shared_religious_trait_add";
        }
        // Unknown faith remains unclassified, and the amendment has no
        // listed-state-faith row. Add at most one non-state branch before
        // the existing final score clamp; no entry rate or border-law veto.
        if(!branch.empty()) {
            if(religion_law)
                score+=static_cast<std::int64_t>(std::llround(p2_catalog_raw_modifier(
                    p2_catalog_canonical_choice(*religion_law),branch)));
            if(active_restrictions&&!listed)
                score+=static_cast<std::int64_t>(std::llround(
                    p2_catalog_raw_modifier(religion_border_amendment,branch)));
        }
    }
    // These canonically named additions target exact verified culture IDs.
    // Use the country evaluating acceptance (including a foreign migration
    // destination), not the current sovereign of the POP's home region.
    const char* amendment_id=nullptr;
    const char* effect_key=nullptr;
    if(evidence.culture=="basque") {
        amendment_id="amendment_reinstated_fueros";
        effect_key="country_basque_cultural_acceptance_add";
    } else if(evidence.culture=="polish") {
        amendment_id="amendment_haiti_polish_naturalization";
        effect_key="country_polish_cultural_acceptance_add";
    }
    if(amendment_id&&p2_active_amendments_.contains(amendment_id)) {
        const auto& adopted=p2_amendments_.at(amendment_id);
        const auto& parent=p2_laws_.at(adopted.law_id);
        if(parent.country==country&&parent.tier!=P2NormTier::local_ordinance&&
           (parent.scope.empty()||parent.scope=="national")&&
           politics::bare_group(parent.domain)=="citizenship"&&
           politics::bare_law(parent.base_choice)==*law&&
           p2_is_active_base(adopted.law_id)) {
            const auto* source=p2_catalog_amendment(amendment_id);
            if(source&&p2_catalog_amendment_applies(*source,parent.base_choice)&&
               (source->possible_country_tags.empty()||
                p2_catalog_list_contains(source->possible_country_tags,country)))
                score=phaseb::add_checked(score,static_cast<std::int64_t>(
                    std::llround(p2_catalog_raw_modifier(amendment_id,effect_key))));
        }
    }
    score=std::clamp<std::int64_t>(score,0,100);
    const auto level=score>=80?P2AcceptanceLevel::full:
                     score>=60?P2AcceptanceLevel::second_class:
                     score>=40?P2AcceptanceLevel::open_prejudice:
                     score>=20?P2AcceptanceLevel::cultural_erasure:
                               P2AcceptanceLevel::violent_hostility;
    return P2AcceptanceView{country,pop.culture,pop.religion,location,
                            static_cast<int>(score),level};
}
// Existing game catalogue has four direct wage-tier rows and no
// full-acceptance row. Both employment consumers share that exact lookup.
inline const char* p2_nativist_wage_key(P2AcceptanceLevel level) {
    static constexpr std::array keys{
        "country_wage_violent_hostility_mult",
        "country_wage_cultural_erasure_mult",
        "country_wage_open_prejudice_mult",
        "country_wage_second_rate_citizen_mult"};
    const auto index=static_cast<unsigned>(level);
    return index<keys.size()?keys[index]:nullptr;
}
inline P2SocialRights IntegratedWorld::p2_social_rights(
        const std::string& country,Id slice,const std::string& region)const {
    P2SocialRights rights;
    const auto view=p2_acceptance(country,slice,region);
    if(!view)return rights;
    const auto law=p2_selected_law(country,"citizenship");
    if(!law)return rights;
    const auto terms=p2_acceptance_law_effect(*law,view->level);
    if(!terms)return rights;
    const auto& nation=p2_national_identities_.at(country);
    const auto& culture=p2_cultures_.at(view->culture);
    rights.known=true;
    rights.score=view->score;
    rights.government=terms->government;
    rights.military=terms->military;
    rights.wage_ppm=terms->wage_ppm;
    if(const auto* key=p2_nativist_wage_key(view->level))
        rights.wage_ppm+=static_cast<int>(p2_active_national_enactment_points(
            country,"amendment_nativist_labour_market",key));
    rights.homeland=culture.homelands.contains(view->region);
    rights.primary=nation.primary_cultures.contains(view->culture);
    rights.assimilate=terms->assimilate&&!rights.homeland&&!rights.primary;
    const auto ppm=[](std::string_view source,std::string_view key) {
        return static_cast<int>(std::llround(p2_catalog_raw_modifier(source,key)*1'000'000.0));
    };
    rights.assimilation_ppm+=terms->assimilation_bonus_ppm+
        ppm(p2_catalog_canonical_choice(*law),"state_assimilation_mult");
    // The compatible education amendment is a direct rate, separate from
    // institution reach and the existing cultural eligibility decision.
    rights.assimilation_ppm+=static_cast<int>(p2_active_national_enactment_points(
        country,"amendment_prussian_education","state_assimilation_mult"));

    const auto church=p2_selected_law(country,"church_and_state");
    if(!church||!p2_religions_.contains(view->religion))return rights;
    const auto& references=p2_religious_references(nation,church,p2_religions_);
    if(references.empty())return rights;
    const bool listed=references.contains(view->religion);
    rights.state_faith=listed&&*church!="total_separation"&&*church!="state_atheism";
    const auto source=p2_catalog_canonical_choice(*church);
    // Wage modifiers are additive on the unadjusted offer. The caller
    // applies statutory floors and checks payroll funding exactly once.
    rights.wage_ppm+=ppm(source,listed?"country_state_religion_wages_mult":
                                        "country_non_state_religion_wages_mult");
    constexpr std::array keys{
        "country_allow_conversion_violent_hostility_bool",
        "country_allow_conversion_cultural_erasure_bool",
        "country_allow_conversion_open_prejudice_bool",
        "country_allow_conversion_second_rate_citizen_bool",
        "country_allow_conversion_full_acceptance_bool"};
    rights.convert=!listed&&(*church!="state_atheism"||p2_religions_.contains("atheist"))&&
        p2_catalog_raw_modifier(source,keys.at(static_cast<unsigned>(view->level)))>0;
    rights.conversion_ppm+=ppm(source,"state_conversion_mult");
    // The public-school amendment is a direct national rate, distinct
    // from institutional school reach. Keep the existing conversion permit,
    // target faith and unincorporated-region scaling unchanged.
    if(p2_selected_law(country,"education_system")=="public_schools")
        rights.conversion_ppm+=static_cast<int>(p2_active_national_enactment_points(
            country,"amendment_church_organised_schools","state_conversion_mult"));
    // The distinctly UBD-tagged church amendment supplies its direct rate
    // only under an active compatible national church law.
    if(*church=="freedom_of_conscience")
        rights.conversion_ppm+=static_cast<int>(p2_active_national_enactment_points(
            country,"amendment_orthodox_conversions","state_conversion_mult"));
    if(p1_region_incorporated(view->region)==std::optional<bool>{false})
        rights.conversion_ppm/=10;
    return rights;
}
inline std::optional<P2AcceptanceLawEffect>
IntegratedWorld::p2_acceptance_effect(
        const std::string& country,Id slice)const {
    const auto view=p2_acceptance(country,slice);
    if(!view)return std::nullopt;
    const auto law=p2_selected_law(country,"citizenship");
    if(!law)return std::nullopt;
    auto effect=p2_acceptance_law_effect(*law,view->level);
    if(effect)
        if(const auto* key=p2_nativist_wage_key(view->level))
            effect->wage_ppm+=static_cast<int>(p2_active_national_enactment_points(
                country,"amendment_nativist_labour_market",key));
    return effect;
}
inline bool IntegratedWorld::p2_citizenship_vote_allowed(
        const std::string& country,Id slice)const {
    if(const auto effect=p2_acceptance_effect(country,slice))
        return effect->can_vote;
    // Missing law/trait source remains "not established", not "score 0".
    // The legacy ballot conditions still apply in unconfigured scenarios.
    return true;
}
inline bool IntegratedWorld::p2_migration_permitted(
        Id source,const std::string& destination_region,MigrationRule rule)const {
    if(!people_.has_slice(source)||destination_region.empty())return false;
    const auto& dem=people_.demographic(
        people_.slice(source).key.demographic);
    const auto from=sovereignty_.find(dem.region);
    if(from==sovereignty_.end())return false;
    if(!sovereignty_.contains(destination_region)) {
        // Old Phase C fiscal/population fixtures can explicitly migrate to
        // an unseeded economic region before any national government/laws
        // exist. Preserve this historic contract. Once a real sovereign
        // government exists the destination must be legally registered.
        return !governments_.contains(from->second)&&
               !p2_national_identities_.contains(from->second);
    }
    const auto& home=from->second;
    const auto& target=sovereignty_.at(destination_region);
    const bool domestic=home==target;
    const bool internal_peasant=domestic&&dem.region!=destination_region&&
        people_.economic(people_.slice(source).key.economic).profession=="peasant";
    if(dem.legal_status=="serf"||internal_peasant) {
        const auto land_reform=p2_selected_law(home,"land_reform");
        if(dem.legal_status=="serf"&&land_reform=="serfdom")return false;
        // Ordinary foreign routes are not the distinct mass-migration mechanic.
        if(internal_peasant&&land_reform&&p2_catalog_raw_modifier(
            p2_catalog_canonical_choice(*land_reform),
            "state_peasants_internal_migration_disallowed_bool")!=0.0)
            return false;
    }
    if(domestic)return true; // border controls are international only
    const auto departure=p2_selected_law(home,"migration");
    const auto arrival=p2_selected_law(target,"migration");
    if(departure==std::optional<std::string>("closed_borders")||
       arrival==std::optional<std::string>("closed_borders"))
        return false;
    if(rule==MigrationRule::ordinary_market) {
        // Vanilla 1.15.3 applies national restrictiveness to each side's own
        // acceptance score: enter and leave, never to a domestic move.
        constexpr auto key="country_migration_restrictiveness_add";
        const auto permits=[&](const std::string& country,const auto& law) {
            auto threshold=p2_active_national_enactment_points(
                country,"amendment_migration_religious_restrictions",key);
            if(law)threshold=phaseb::add_checked(threshold,static_cast<std::int64_t>(
                std::llround(p2_catalog_raw_modifier(
                    p2_catalog_canonical_choice(*law),key)*1'000'000.0)));
            if(threshold<=0)return true;
            const auto view=p2_acceptance(country,source,country==target?destination_region:dem.region);
            return view&&static_cast<std::int64_t>(view->score)*1'000'000>=threshold;
        };
        return permits(home,departure)&&permits(target,arrival);
    }
    // The explicit scenario/demography route retains its existing gate.
    if(arrival==std::optional<std::string>("migration_controls")) {
        // Unresolved culture/faith evidence is NOT treated as automatically
        // accepted. Fail closed for new controlled international migration.
        const auto view=p2_acceptance(target,source,destination_region);
        if(!view||view->score<40)return false;
    }
    return true;
}
inline void IntegratedWorld::apply_market_job_migration(
        std::map<std::string,MarketJobMigrationRegion> observations,
        int min_gain_bp,bool use_realized_living_conditions) {
    require_stage({10});
    ensure(min_gain_bp>0&&min_gain_bp<=10'000,
           "invalid migration welfare improvement");
    // Adaptive campaigns use the existing realized household consumption
    // statistic. Explicit legacy scenarios retain the food-coverage pilot.
    std::map<std::string,std::vector<std::string>> destinations;
    for(const auto& [region,row]:observations) {
        ensure(!row.market.empty()&&sovereignty_.contains(region)&&row.open_jobs>=0&&
               (!row.staple_coverage_bp||
                (*row.staple_coverage_bp>=0&&*row.staple_coverage_bp<=10'000)),
               "invalid observed market migration region");
        if((use_realized_living_conditions||row.staple_coverage_bp)&&row.open_jobs>0)
            destinations[row.market].push_back(region);
    }
    if(destinations.empty())return;
    struct Origin { People population{}, unemployed{}, remaining{}; };
    struct ReceivingLabor { People paid_or_self_employed{}, total_employed{}, unemployed{}; };
    std::map<std::string,Origin> outflow;
    std::map<std::string,ReceivingLabor> labor;
    struct Welfare {People covered{},sum{};};
    std::map<std::string,Welfare> welfare;
    struct Candidate { Id slice; People unemployed; int coverage; };
    std::vector<Candidate> starting_population;
    for(const auto& [id,row]:people_.slices()) {
        const auto& dem=people_.demographic(row.key.demographic);
        const auto origin=observations.find(dem.region);
        if(origin==observations.end()||(!use_realized_living_conditions&&!origin->second.staple_coverage_bp)||
           !destinations.contains(origin->second.market))continue;
        auto& counters=outflow[dem.region];
        counters.population=phaseb::add_checked(counters.population,row.count);
        const auto unemployed=people_.unemployed_in_slice(id);
        counters.unemployed=phaseb::add_checked(counters.unemployed,unemployed);
        const auto& economic=people_.economic(row.key.economic);
        if((use_realized_living_conditions||origin->second.open_jobs>0)&&!living_.empty()) {
            if(const auto it=living_.find(row.key.household);it!=living_.end()&&it->second.realized_bp>=0) {
                auto& w=welfare[dem.region];
                w.covered=phaseb::add_checked(w.covered,row.count);
                w.sum=phaseb::add_checked(w.sum,phaseb::mul_checked(row.count,it->second.realized_bp));
            }
        }
        if(origin->second.open_jobs>0&&people_.labor_participates(id)) {
            auto& dest=labor[dem.region];
            dest.unemployed=phaseb::add_checked(dest.unemployed,unemployed);
            const bool subsistence=economic.livelihood=="subsistence";
            const auto employed=subsistence||economic.livelihood=="self_employed"
                ?row.count:people_.employed(id);
            dest.total_employed=phaseb::add_checked(dest.total_employed,employed);
            if(!subsistence)
                dest.paid_or_self_employed=phaseb::add_checked(dest.paid_or_self_employed,employed);
        }
        if(unemployed>0&&
           (economic.profession=="worker"||economic.profession=="unskilled_worker")&&
           people_.household(row.key.household).region==dem.region&&
           people_.eligible_for(id,phaseb::JobRequirements{}))
            starting_population.push_back({id,unemployed,origin->second.staple_coverage_bp.value_or(0)});
    }
    std::map<std::string,int> realized;
    if(use_realized_living_conditions) {
        for(const auto& [region,counters]:outflow) {
            const auto it=welfare.find(region);
            if(it!=welfare.end()&&it->second.covered>0&&it->second.covered==counters.population)
                realized.emplace(region,static_cast<int>(it->second.sum/it->second.covered));
        }
        for(auto& [market,regions]:destinations) {
            (void)market;
            std::erase_if(regions,[&](const auto& region){return !realized.contains(region);});
        }
        const auto origin_region=[&](const Candidate& starting)->const std::string& {
            const auto& pop=people_.slice(starting.slice);
            return people_.demographic(pop.key.demographic).region;
        };
        std::erase_if(starting_population,[&](const Candidate& starting){
            return !realized.contains(origin_region(starting));
        });
        for(auto& starting:starting_population)
            starting.coverage=realized.at(origin_region(starting));
    }
    const auto signal=[&](const std::string& region){
        return use_realized_living_conditions?realized.at(region):
            *observations.at(region).staple_coverage_bp;
    };
    // Sourced labor component only, in hundredths of an attraction point.
    // Unknown labor denominators leave ties unresolved rather than
    // inventing a score; the realized statistic is not the full original
    // game's attraction formula.
    const auto scaled_ratio=[](People n,People d,int limit) {
        if(n>=d)return limit;
        if(n<=std::numeric_limits<People>::max()/limit)
            return static_cast<int>(n*limit/d);
        People remainder=0;
        int q=0;
        for(int i=0;i<limit;++i) {
            if(remainder>=d-n){remainder-=d-n;++q;}
            else remainder+=n;
        }
        return q;
    };
    for(auto& [market,regions]:destinations) {
        (void)market;
        std::set<int> unknown_coverage;
        std::map<std::string,int> score;
        std::set<int> incomplete_welfare;
        std::map<std::string,int> welfare_score;
        for(const auto& region:regions) {
            const auto& obs=observations.at(region);
            const auto w=welfare.find(region);
            if(!use_realized_living_conditions) {
                if(w==welfare.end()||!w->second.covered||w->second.covered!=outflow.at(region).population)
                    incomplete_welfare.insert(signal(region));
                else welfare_score.emplace(region,static_cast<int>(w->second.sum/w->second.covered));
            }
            const auto sample=labor.find(region);
            if(sample==labor.end()||sample->second.paid_or_self_employed==0) {
                unknown_coverage.insert(signal(region));
                continue;
            }
            const auto& census=sample->second;
            // The 1.15.3 defines use non-subsistence employment for vacancies,
            // but all employment for the unemployment penalty.
            score.emplace(region,scaled_ratio(obs.open_jobs,census.paid_or_self_employed,3000)-
                                 scaled_ratio(census.unemployed,census.total_employed,5000));
        }
        std::stable_sort(regions.begin(),regions.end(),[&](const auto& a,const auto& b) {
            const auto ac=signal(a);
            const auto bc=signal(b);
            if(ac!=bc)return ac>bc;
            // Only compare complete cohorts, using the same ordering for
            // the whole tie group. One VIC2.5 basket step = 1,000 bp.
            const auto rank=[&](const std::string& region) {
                const int work=unknown_coverage.contains(ac)?0:score.at(region);
                return work+(use_realized_living_conditions||incomplete_welfare.contains(ac)?0:welfare_score.at(region)/5);
            };
            return rank(a)>rank(b);
        });
    }
    for(auto& [region,counters]:outflow) {
        (void)region;
        // Vanilla 1.15.3 adds 5% of origin unemployment after the 0.5%
        // population clamp. Food coverage, receiving jobs and legal bars
        // remain separate pilot constraints; this is not the pull formula.
        counters.remaining=counters.population>=20'000
            ?phaseb::add_checked(counters.population/200,counters.unemployed/20):0;
    }
    // Weekly receiving room is shared by every origin. Snapshot unemployment
    // before moving anyone. No transport-edge capacity is a state infrastructure
    // score, so use only the reference's base allowance here.
    for(auto& [region,obs]:observations) {
        if(obs.open_jobs<=0)continue;
        const auto residents=outflow.find(region);
        const People jobless=residents==outflow.end()?0:residents->second.unemployed;
        const auto room=std::max<People>(0,500-jobless/20);
        obs.open_jobs=std::min(obs.open_jobs,room);
    }
    // An arrival can merge into a pre-existing slice. Processing higher
    // coverage first ensures arrivals never move again during this pass.
    std::stable_sort(starting_population.begin(),starting_population.end(),
        [](const auto& a,const auto& b) {return a.coverage>b.coverage;});
    for(const auto& starting:starting_population) {
        const auto& row=people_.slice(starting.slice);
        const auto origin=people_.demographic(row.key.demographic).region;
        auto& budget=outflow.at(origin).remaining;
        People remaining=starting.unemployed;
        for(const auto& target:destinations.at(observations.at(origin).market)) {
            if(budget<=0||remaining<=0)break;
            auto& receiving=observations.at(target);
            if(signal(target)-starting.coverage<min_gain_bp)break;
            if(receiving.open_jobs<=0||!p2_migration_permitted(
                    starting.slice,target,MigrationRule::ordinary_market))continue;
            const auto count=std::min({budget,remaining,receiving.open_jobs});
            auto hh=people_.household(people_.slice(starting.slice).key.household);
            hh.region=target;
            hh.household_count_estimate=0;
            const auto away=people_.household_profile(hh);
            (void)people_.migrate(starting.slice,count,target,away,0);
            budget-=count;
            remaining-=count;
            receiving.open_jobs-=count;
        }
    }
}

// Emancipation is an actual Phase B legal-status transition on a single
// staged day, not an abstract POP bonus. Membership/personal identity
// references follow the same people and money/asset ownership is unchanged.
inline void IntegratedWorld::phase_time_enforce_abolition() {
    require_stage({10});
    if(p2_emancipation_due_.empty())return;
    std::vector<Id> affected;
    for(const auto& [slice,pop]:people_.slices()) {
        const auto& dem=people_.demographic(pop.key.demographic);
        const auto it=sovereignty_.find(dem.region);
        if(it==sovereignty_.end()||
           !p2_emancipation_due_.contains(it->second))continue;
        const bool slavery_abolished=
            p2_selected_law(it->second,"slavery")==
                std::optional<std::string>("slavery_banned");
        const bool land_emancipated=dem.legal_status=="serf"&&
            p2_selected_law(it->second,"land_reform")!=
                std::optional<std::string>("serfdom");
        if((slavery_abolished&&
            (dem.legal_status=="slave"||dem.legal_status=="enslaved"))||
           land_emancipated)affected.push_back(slice);
    }
    for(const auto source:affected) {
        if(!people_.has_slice(source))continue;
        const auto row=people_.slice(source);
        const auto dem=people_.demographic(row.key.demographic);
        ensure(assigned(source)==0,
               "P2 emancipation of deployed soldiers requires prior discharge");
        const auto employed=people_.employed(source);
        const auto next=people_.change_identity(
            source,row.count,dem.culture,dem.religion,"free",employed);
        if(next==source)continue;
        // Move actual club/union memberships without creating population.
        std::vector<std::pair<std::string,People>> memberships;
        for(const auto& [key,n]:membership_)
            if(key.first==source&&n>0)memberships.push_back({key.second,n});
        for(const auto& [group,n]:memberships) {
            membership_.erase({source,group});
            auto& target=membership_[{next,group}];
            target=phaseb::add_checked(target,n);
            ensure(target<=people_.slice(next).count,
                   "P2 emancipation duplicated organized membership");
        }
        if(auto it=p3_attitudes_.find(source);it!=p3_attitudes_.end()) {
            auto attitude=it->second;
            attitude.slice=next;
            if(!p3_attitudes_.contains(next))
                p3_attitudes_.emplace(next,std::move(attitude));
            p3_attitudes_.erase(it);
        }
        for(auto& [anchor,actual]:person_anchors_)
            if(actual==source)actual=next;
        if(auto it=anchor_counts_.find(source);it!=anchor_counts_.end()) {
            const auto n=it->second;
            anchor_counts_.erase(it);
            auto& target=anchor_counts_[next];
            target=phaseb::add_checked(target,n);
            ensure(target<=people_.slice(next).count,
                   "P2 named person identity overallocated by abolition");
        }
        events_.push_back("p2-actual-pop-legal-status-emancipated");
    }
    p2_emancipation_due_.clear();
}
} // namespace vic25::phasec
