//This program is free software: you can redistribute it and/or modify
//it under the terms of the GNU General Public License as published by
//the Free Software Foundation, either version 3 of the License, or
//(at your option) any later version.

//This program is distributed in the hope that it will be useful,
//but WITHOUT ANY WARRANTY; without even the implied warranty of
//MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
//GNU General Public License for more details.

#include "prodwn.h"
#include "ui_prodwn.h"
#include <huggle_core/generic.hpp>
#include <huggle_core/apiquery.hpp>
#include <huggle_core/apiqueryresult.hpp>
#include <huggle_core/exception.hpp>
#include <huggle_core/wikiedit.hpp>
#include <huggle_core/wikipage.hpp>
#include <huggle_core/wikisite.hpp>
#include <huggle_core/wikiuser.hpp>
#include <huggle_core/wikiutil.hpp>
#include <huggle_ui/uigeneric.hpp>
#include <QUrl>

using namespace Huggle;

ProdWn::ProdWn(WikiEdit *edit, QWidget *parent) : QDialog(parent), ui(new Ui::ProdWn)
{
    this->ui->setupUi(this);
    this->edit = edit;
    this->setWindowTitle("Deletion of " + edit->Page->PageName);
}

ProdWn::~ProdWn()
{
    // The queries may be still running, in that case they must not call back to deleted window
    if (this->qEdit != nullptr)
        this->qEdit->DetachCallbacks();
    if (this->qFounder != nullptr)
        this->qFounder->DetachCallbacks();
    delete this->ui;
}

bool ProdWn::WatchlistEdit()
{
    return this->ui->checkBox_2->isChecked();
}

bool ProdWn::Message()
{
    return this->ui->checkBox->isChecked();
}

void ProdWn::EnableUI()
{
    this->ui->lineEdit->setEnabled(true);
    this->ui->checkBox->setEnabled(true);
    this->ui->checkBox_2->setEnabled(true);
    this->ui->pushButton->setEnabled(true);
}

void ProdWn::PageTagged()
{
    if (this->WatchlistEdit())
        WikiUtil::Watchlist(this->edit->Page);

    // if we don't want to send a message we can quit this
    if (!this->Message())
        this->close();
    else if (this->edit->Page->FounderKnown())
        this->notifyFounder(this->edit->Page->GetFounder());
    else
        this->retrieveFounder();
}

void ProdWn::retrieveFounder()
{
    this->qFounder = new ApiQuery(ActionQuery, this->edit->GetSite());
    this->qFounder->Parameters = "prop=revisions&titles=" + QUrl::toPercentEncoding(this->edit->Page->PageName) +
                                 "&rvdir=newer&rvlimit=1&rvprop=" + QUrl::toPercentEncoding("ids|user|timestamp");
    this->qFounder->Target = this->edit->Page->PageName + " (retrieving founder)";
    this->qFounder->CallbackOwner = this;
    this->qFounder->SuccessCallback = &ProdWn::FounderSuccess;
    this->qFounder->FailureCallback = &ProdWn::FounderFailure;
    this->qFounder->Process();
}

void *ProdWn::FounderSuccess(Query *query)
{
    ProdWn *form = static_cast<ProdWn*>(query->CallbackOwner);
    bool failed = false;
    QString error;
    QString founder = WikiUtil::EvaluatePageFounder(static_cast<ApiQuery*>(query)->GetApiQueryResult(), &failed, &error);
    if (failed)
    {
        form->founderFail(error);
    } else
    {
        form->edit->Page->SetFounder(founder);
        form->notifyFounder(founder);
    }
    query->UnregisterConsumer(HUGGLECONSUMER_CALLBACK);
    return nullptr;
}

void *ProdWn::FounderFailure(Query *query)
{
    static_cast<ProdWn*>(query->CallbackOwner)->founderFail(query->GetFailureReason());
    query->UnregisterConsumer(HUGGLECONSUMER_CALLBACK);
    return nullptr;
}

void ProdWn::notifyFounder(const QString &founder)
{
    WikiUser creator(founder, this->edit->GetSite());
    QString message = "Proposed deletion of " + this->edit->Page->PageName;
    WikiUtil::MessageUser(&creator, "{{subst:Proposed deletion notify|" + this->edit->Page->PageName + "}} ~~~~", message, message);
    this->close();
}

void ProdWn::founderFail(const QString &reason)
{
    QString text = "The page " + this->edit->Page->PageName + " was nominated for deletion, but its creator was not notified: " + reason;
    this->close();
    UiGeneric::MessageBox("Creator not notified", text, MessageBoxStyleWarning);
}

static void Failed(Query *qr)
{
    if (!qr->CallbackOwner)
        throw new Huggle::NullPointerException("local qr->CallbackOwner", BOOST_CURRENT_FUNCTION);
    ((ProdWn*)qr->CallbackOwner)->EnableUI();
    UiGeneric::MessageBox("Failed", "Unable to edit page: " + qr->GetFailureReason());
    qr->UnregisterConsumer(HUGGLECONSUMER_CALLBACK);
}

static void Finished(Query *qr)
{
    if (!qr->CallbackOwner)
        throw new Huggle::NullPointerException("local qr->CallbackOwner", BOOST_CURRENT_FUNCTION);
    ((ProdWn*)qr->CallbackOwner)->PageTagged();
    qr->UnregisterConsumer(HUGGLECONSUMER_CALLBACK);
}

void ProdWn::on_pushButton_clicked()
{
    if (this->ui->lineEdit->text().isEmpty())
    {
        UiGeneric::MessageBox("No reason", "You didn't provide any reason", MessageBoxStyleNormal, false);
        return;
    }
    this->ui->checkBox->setEnabled(false);
    this->ui->checkBox_2->setEnabled(false);
    this->ui->pushButton->setEnabled(false);
    this->ui->lineEdit->setEnabled(false);
    this->qEdit = WikiUtil::PrependTextToPage(edit->Page, QString(HUGGLE_PROD) + this->ui->lineEdit->text() + "}}\n", "Nominating page for deletion");
    this->qEdit->CallbackOwner = this;
    this->qEdit->FailureCallback = (Callback)Failed;
    this->qEdit->SuccessCallback = (Callback)Finished;
}
